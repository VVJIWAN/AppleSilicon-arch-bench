# AppleSilicon-arch-bench (`m6-arch-bench`)

Apple M6 (32 GB Unified Memory, macOS 27.3.1)의 **3-계층 비대칭 CPU 토폴로지(`Super` / `Performance` / `Efficiency`)**, **XNU QoS 스케줄링/격리**, **Accelerate 공유 행렬 유닛 병목**, **통일 메모리 Roofline 및 CPU↔GPU 동시 경합**을 비특권 환경(`sudo` 미사용)에서 정량화한 마이크로벤치마크 저장소입니다.

## 하드웨어 토폴로지 (`sysctl` 실측)

| Perflevel | Name | Cores | L1I | L1D | L2 | `cpusperl2` | `sharesl2` |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `0` | `Super` | `2` | 192 KB | **128 KB** | 20 MB | `2` | `2` |
| `1` | `Performance` | `4` | 128 KB | **64 KB** | 20 MB | `4` | `1` |
| `2` | `Efficiency` | `6` | 160 KB | **96 KB** | 8 MB | `6` | `N/A` |

- `hw.ncpu=12`, `hw.nperflevels=3`, `hw.memsize=34359738368` (32 GiB), `hw.cachelinesize=128 B`, `hw.tbfrequency=24 MHz` (`mach_timebase_info=125/3`).
- **설계 단서**: macOS Apple Silicon은 `taskset` 같은 하드웨어 코어 핀닝을 지원하지 않지만, M6의 **비단조적 L1D 크기(`P=64KB < E=96KB < S=128KB`)**와 L2 크기(`E=8MB` vs `S/P=20MB`)를 Sattolo 단일 순환 128B 포인터 체이싱과 결합하면 `sudo powermetrics` 없이도 계층 배치를 추론할 수 있습니다.

## 주요 실측 결과 (`v2`)

- 설계서 및 방법론: [m6-arch-bench/PLAN.md](m6-arch-bench/PLAN.md)
- 상세 요약: [summary_v2.md](m6-arch-bench/results/summary_v2.md) (초기 `full` / `full_ext` 기록도 보존)
- 메타데이터 출처: `v2` CSV/JSONL의 `git_commit=5289f69`, `git_dirty=true`, `ac_power=AC Power`, `low_power_mode=0`, `vm.swapusage` 시작·종료 `0.38 / 1024.00 MB` (`swaps=0`, 발열 경고 없음)

![Apple M6 Unified Memory Roofline (v2)](m6-arch-bench/results/roofline_v2.png)

![Apple M6 6-Thread S/P/E Cache Fingerprint (v2)](m6-arch-bench/results/cache_tiers_v2.png)

### 1. 통일 메모리 Roofline (CPU NEON · Accelerate · Metal GPU)
- **DRAM 대역폭 수렴 (128 MB/배열)**: CPU STREAM 최대 **`142.81 GB/s`** (`stream_scale`, 2T) vs Metal GPU STREAM 최대 **`148.88 GB/s`** (`gpu_stream_triad`, `GPU_TS`).
- **연산 피크**:
  - CPU NEON FP32 FMA 피크 (12T, 24-스트림·동적 작업 분배): **`994.7 GFLOP/s`** (`clean_r1~r3` 중앙값, CV `0.43%`; 1T `127.4`)
    - 기존 `neon_fp32_fma_peak`의 `611.93 GFLOP/s`(v2)는 피크가 아니다. 스레드마다 같은 양을 주고 가장 느린 E 코어를 기다리며, 12-스트림이라 1T도 파이프를 다 채우지 못한다. 아래 재현성·전력 표의 NEON 값은 이 고정 작업량 커널 기준이다.
  - CPU Accelerate `cblas_sgemm` (`MT`, `N=1024`): **`2183.60 GFLOP/s`**
  - Metal GPU 커스텀 MSL `gpu_fp32_fma_peak`: **`3791.60 GFLOP/s`** (`full_ext` `4279.79`)
  - Metal GPU `MPSMatrixMultiplication` FP32 (`N=2048`): **`4872.97 GFLOP/s`**
  - Metal GPU 커스텀 MSL `gpu_fp16_fma_peak`: **`7339.21 GFLOP/s`**
  - Metal GPU `MPSMatrixMultiplication` FP16 (`N=2048`): **`20137.58 GFLOP/s`** (**FP16 셰이더 FMA 대비 2.74배**, **MPS FP32 대비 4.13배**)

### 2. CPU ↔ Metal GPU 통일 메모리 동시 경합 (`coexec_bench` `v2`, 스레드별 비중첩 256 MB/배열)
`v1` 초안에서 나타났던 `4 MB` 청크 공용 배열 순회 기반 L2/SLC 캐시 재사용(`268.12 GB/s`)을 제거하기 위해 `256 MB/배열` 비중첩 분할로 수정했습니다.

| CPU Workload | CPU QoS | CPU T | GPU Workload | CPU BW (GB/s) | GPU BW (GB/s) | Combined BW (GB/s) |
| --- | --- | --- | --- | --- | --- | --- |
| `none` | `N/A` | `0` | `gpu_stream_triad` | `N/A` | `148.02` | `N/A` |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `gpu_stream_triad` | `57.65` (39%) | `89.64` (61%) | **`148.01`** |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `gpu_stream_triad` | `60.78` (43%) | `79.12` (57%) | **`140.50`** |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `gpu_stream_triad` | `59.02` (41%) | `85.63` (59%) | **`144.88`** |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `gpu_stream_triad` | `66.68` (48%) | `73.60` (52%) | **`138.61`** |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `gpu_stream_triad` | `20.45` (15%) | `115.85` (85%) | **`135.40`** |

- **참고**: 비율(`39%/61%` 등)은 `cpu_med / (cpu_med + gpu_med)` 기준이며, `Combined BW` 열은 `median(c_i + g_i)` 값이므로 두 수치 사이에 소폭 차이(`-1.68 ~ +0.72 GB/s`)가 있음. `1 MB` 청크 종료 시점에만 측정 플래그를 검사하므로 최악 경계 오차는 약 `1~2%`.

### 3. Accelerate (`cblas_sgemm`) 동시 실행: 포화와 작업셋 효과 (`clean_r1~r3`, `N=3` 중앙값)
- `BLASSetThreading(BLAS_THREADING_SINGLE_THREADED)`는 macOS `vecLib`의 **스레드 로컬 설정**이므로 워커 스레드 안에서 호출한다. 원본: `m6-arch-bench/results/roofline_cpu_clean_r{1,2,3}.{csv,jsonl}` (`git_commit=ad75b93`, `git_dirty=false`).

| `N` (작업셋/스레드) | 1T | 2T | 3T | 4T | 6T | 8T | 12T |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `256` (0.75 MB) | `1733` | `1887` | `1834` | `1880` | `1877` | `2191` | `2149` |
| `512` (3 MB) | `1746` | `1986` | `1932` | `1970` | `1831` | `2198` | `1944` |
| `1024` (12 MB) | `1949` | `1949` | `1023` | `764` | `593` | `890` | `883` |

(단위 GFLOP/s, 합산 처리량)

- **포화**: 모든 `N`에서 스레드를 늘려도 1T의 `1.3배`를 넘지 못한다. 코어별 독립 유닛이 아닌 공유 행렬 유닛이라는 가설과 부합한다 *(정확한 백엔드는 하드웨어 카운터 부재로 미검증)*.
- **감소**: 다중 스레드에서의 급락은 `N=1024`에서만 나타나므로 행렬 유닛 직렬화로 설명할 수 없다. 스레드당 12 MB 작업셋의 캐시/메모리 압박이 유력하나 직접 원인은 미규명이다.
- `MULTI_THREADED`의 `eff_cpu_threads` (`getrusage`)는 `N=1024~4096`에서 `1.95~1.99`다.
- `N=1024` 다중 스레드의 절대값은 실행 조건에 민감하다. `clean` 3회의 CV는 `2T 21%`, `3T 18%`, `4T 14%`이며, `2T`도 한 번은 `1320`으로 떨어졌다. 단독 스위트로 1회 실행한 `accel_fix`에서는 `3T 1739`, `6T 965`, `12T 1328`이었다(감소 경향은 동일).
- *(무효 데이터: `full_ext`/`v2`/`v3`/`pm_v3`의 `accelerate_sgemm_parallel`과 `accelerate_sgemm_st` 행은 메인 스레드에만 설정을 적용해 실제로는 멀티스레드로 동작했다. `_st` 행의 `eff_cpu_threads=1.0`은 측정값이 아닌 상수였고, `accel_fix`의 `_st` 행 중 점유 스피너가 있는 행은 스피너의 CPU 시간이 섞였다. 원본 CSV/JSONL은 보존하고, 요약과 Roofline 그림에서는 무효로 표시하거나 제외했다.)*

### 4. 비단조 L1D/L2 계층 지문 & QoS 격리 (`cpu_tiers_bench` `v2`)
- **무할당 6-스레드 동시 배리어 (`parallel_tier_fingerprint`)**:
  - `par6_ui` (6개): 곡선이 급등 후 다시 내려가는 비단조 형태가 많아 **계층을 판정할 수 없다** (v2에서 5개 `Ambiguous`, `t1`은 `Efficiency`로 오판정). 측정 중 S↔P 이동과 부합한다.
  - `par6_bg_t1..t5` (5/6): **`10.4~10.5 GFLOP/s`**, **`96 KB` L1D 초과 급등** (`96 KB` `5.58~5.65` → `112 KB` `14.83~15.68 ns`, `Efficiency` 후보).
  - `par6_bg_t0` (1/6): **`112.1 GFLOP/s`**, **`128 KB` L1D 초과 급등** (`160 KB` `2.41 ns`, `20 MB` L2 급등 — 유휴 여유 시 1개 스레드 기회적 배치).
- **간섭 원인 분해 (`USER_INTERACTIVE` 1T 전경)**:
  - `bg_e6_stream` (`BACKGROUND` 6T 스트리밍): `32KB~4MB` 변화 `-0.6% ~ +1.4%`, `16MB` `+10.7%`, **`32MB` `31.57 → 63.54 ns (+101.3%)`**. 즉 QoS 격리는 L2에 들어가는 작업셋까지만 유효하고, DRAM 영역은 보호되지 않는다 (`32MB` 반복: `full_ext` `+156%`, `v3` `+189% / +128% / +102%`, `pm_v3` `+3%`로 편차가 큼).
  - `bg_p4_stream` (`USER_INITIATED` 4T 스트리밍): `80KB` `+71.2%`, `16MB` **`7.43 → 166.14 ns (+2135.7%)`**, `32MB` `31.57 → 165.88 ns (+425.5%)`.

## 5. 독립 반복 재현성 (`N=3`, `v3_r1~r3`) & 180초 열/전력 예산 공유 (`v3`)

- 상세 분석: [reproducibility_and_thermal_v3.md](m6-arch-bench/results/reproducibility_and_thermal_v3.md) / [reproducibility_v3.csv](m6-arch-bench/results/reproducibility_v3.csv)
- 메타데이터: `git_commit=ee503a0`, `AC Power`, `low_power_mode=0`, `vm.swapusage` 시작·종료 `0.38 / 1024.00 MB` (`swaps=0`, 발열 경고 없음)

- **절차 위반 고지**: [PLAN.md](m6-arch-bench/PLAN.md) 7.1은 클린 커밋 실행을 요구하지만 `v3_r1~r3`와 `thermal_v3`는 `git_dirty=true`에서 실행됐다. 따라서 실행 바이너리의 소스를 커밋만으로 특정할 수 없다. 3절과 NEON 피크의 기준값은 클린 커밋에서 다시 잰 `clean_r1~r3`이며, 커밋 전 예비 측정인 `audit_r1~r3`(`git_dirty=true`)도 보존한다.

### 핵심 지표 재현성 (중앙값·변동계수 CV%)
| Metric | Mean | Std | CV (%) |
| --- | --- | --- | --- |
| `dep_int_shiftxor (UI 1T)` | `0.631 ns` | `0.000` | **`0.04%`** |
| `mps_sgemm FP32 (N=2048)` | `4868.2 GF/s` | `5.1` | **`0.10%`** |
| `dep_fp32_fma (UI 1T)` | `0.654 ns` | `0.001` | **`0.18%`** |
| `sweep UI T=2` | `214.5 GF/s` | `0.4` | **`0.19%`** |
| `accelerate_sgemm_mt (N=2048)` | `2221.4 GF/s` | `8.3` | **`0.37%`** |
| `coexec: solo GPU triad (256MB)` | `145.54 GB/s` | `0.57` | **`0.39%`** |
| `sweep BG T=12` | `156.8 GF/s` | `0.7` | **`0.42%`** |
| `accelerate_sgemm_par (T=12)` *(무효, 3절 참고)* | `1424.6 GF/s` | `10.2` | **`0.72%`** |
| `mps_hgemm FP16 (N=2048)` | `20309.0 GF/s` | `161.6` | **`0.80%`** |
| `neon_fp32_fma_peak (12T, 고정 작업량)` | `611.6 GF/s` | `5.0` | **`0.82%`** |
| `chase_160KB (UI 1T)` | `2.443 ns` | `0.023` | **`0.94%`** |
| `coexec: UI 6T + GPU combined` | `147.85 GB/s` | `1.49` | **`1.01%`** |
| `gpu_stream_triad (128MB)` | `148.07 GB/s` | `2.12` | **`1.43%`** |
| `mixed bg_p4_stream chase_16MB` | `156.33 ns` | `8.83` | **`5.65%`** |
| `mixed bg_e6_stream chase_16MB` | `10.95 ns` | `4.80` | `43.88%` *(r3 16.49ns 스파이크)* |

### 180초 연속 부하 열 안정성 & SoC 전력 예산 공유 (`thermal_v3`)
![Apple M6 Sustained Thermal & SoC Power-Budget Behavior (v3)](m6-arch-bench/results/thermal_sustained_v3.png)

| Phase | Device | Burst Med (GF/s) | Tail Med (GF/s) | Tail/Burst | Combined/Solo |
| --- | --- | --- | --- | --- | --- |
| `cpu_12t_neon_solo` (60s) | CPU 12T | `700.2` | `689.7` | **`98.5%`** | `N/A` |
| `gpu_mps_fp32_solo` (60s) | Metal GPU | `4633.9` | `4679.1` | **`101.0%`** | `N/A` |
| `soc_combined_cpu12t_gpu` (60s) | CPU 12T | `618.9` | `602.3` | `97.3%` | **`87.3%`** |
| `soc_combined_cpu12t_gpu` (60s) | Metal GPU | `4409.3` | `3552.6` | **`80.6%`** | **`75.9%`** |

- 단독 60초 부하에서는 CPU(`98.5%`)·GPU(`101.0%`) 모두 사실상 스로틀링이 없음.
- 그러나 **메모리 접근이 없는 12T CPU 레지스터 FMA**와 GPU `N=2048` FP32 GEMM을 동시에 60초 가동하면, **`sec 9`~`sec 31` 구간에서 CPU가 `517.3~559.7 GF/s`로 일시 저하된 뒤 `sec 51~59`에 `~602 GF/s` (`87.3%`)로 회복하는 동안 GPU는 `3552.6 GF/s` (`75.9%`)로 낮아지는 변화**가 관측됨. SoC 열/전력 예산 공유와 부합하지만 **원인은 미규명**이다 *(단일 실행, 고정 페이즈 순서, `thermal_v3` 구간 전력·클럭 미수집)*.

## 6. `sudo powermetrics` 하드웨어 Ground-Truth 교차 검증 (`pm_v3`, `Mac18,5`)

- 상세 검증표/요약 JSON: [powermetrics_validation_pm_v3.md](m6-arch-bench/results/powermetrics_validation_pm_v3.md), [pm_v3_summary.json](m6-arch-bench/results/pm_v3_summary.json) (원본 `pm_v3.plist`는 `.gitignore` 제외)

![Apple M6 powermetrics Hardware Telemetry (pm_v3)](m6-arch-bench/results/powermetrics_timeline_pm_v3.png)

| Domain | CPU IDs | DVFM (MHz) | Avg / Peak Freq | Avg / Peak Active | Avg / Peak Power |
| --- | --- | --- | --- | --- | --- |
| `E-Cluster` | `0..5` (6C) | `972–2940` | `1558.8 / 2940.0` | `59.9% / 100.0%` | *(CPU 합산)* |
| `PS-Cluster` | `6..11` (6C) | `1440–4788` | `4424.6 / 4787.9` | `97.9% / 100.0%` | *(CPU 합산)* |
| `Metal GPU` | `GPU` | `502–1735` | `1493.6 / 1735.0` | `12.4% / 100.0%` | `0.89 / 19.50 W` |
| `CPU Total` | `0..11` (12C) | `972–4788` | `N/A` | `N/A` | `9.49 / 23.25 W` |
| **`Combined (CPU+GPU+ANE)`** | `합산` | `N/A` | `N/A` | `N/A` | **`10.38 / 26.04 W`** |

- `combined_power`는 CPU+GPU+ANE 도메인의 합이며(174개 표본 모두 `0.09 mW` 이내 일치), DRAM 등을 포함한 패키지 전력이 아니다.
- **비특권 추론과의 대조 검증**:
  - 다른 PS 코어 활성 `<20%`인 순수 1C 표본 **30건** 전수가 **`cpu 6` (22건), `cpu 7` (8건)**에 집중됨 (전체 E 유휴 1C 필터 35건: `cpu 6` 25건, `cpu 7` 10건, `cpu 8..11`: 0건; 2C 쌍 `(6,7)` 단독 10건; 순수 1C 평균 **`3.23 W` @ `4762.9 MHz`**).
  - `par6_bg` 구간(`t=56..60s`)에서 PS 활성은 `cpu 6-7` 합계 약 1코어, E 활성은 `cpu 0-5` 합계 약 5코어로, 같은 `pm_v3` 실행의 L1D 지문(`t0` Super, `t1..t5` Efficiency)과 **계층별 스레드 수가 일치**한다. 스레드가 `cpu 6↔7`과 E 코어 사이를 옮겨 다녀 코어 단위 대응은 확인할 수 없다.
  - **판정기의 한계**: 초기 판정기는 `pm_v3`의 E 스레드 5개를 모두 `Performance`로 오판정했다. 기준선을 `≤64KB` 최댓값으로 바꾸고 비단조 곡선을 `Ambiguous`로 분리한 뒤 `v2`/`v3`/`pm_v3`의 `par6_bg` E 스레드 25개가 모두 맞지만, 이는 같은 데이터를 보고 고친 사후 수정이다. `par6_ui`에서는 PS 코어에서 돈 스레드 30개 중 6개가 여전히 `Efficiency`로 나온다.
  - **물리 클러스터 및 관측 합산 전력**: `powermetrics`는 M6를 6코어 통합 **`PS-Cluster` (`1440–4788 MHz`, 20 DVFM states)** + 6코어 **`E-Cluster` (`972–2940 MHz`, 7 DVFM states)**로 보고함. 피크 도메인 합(`CPU 23.25 W + GPU 19.50 W = 42.74 W`) 대비 본 `pm_v3` 수집 구간의 `combined_power` 최댓값은 **`26.04 W`**(`coexec_pm_v3` `Exp 2C` 시점의 관측 하한; 하드웨어 절대 상한 자체는 `thermal_v3` `powermetrics` 미수집으로 미검증).
  - **전력 효율(GF/s/W)은 산출하지 않는다**: 관측 피크는 500 ms 평균의 최댓값이라 더 짧은 커널의 전력 상한이 아니다. `pm_v3`의 총 실행 시간은 NEON 12T `743 ms`, MPS FP32 `70 ms`, FP16 `17 ms`(`N=2048`)로, 완전한 500 ms 창이 보장되는 `1000 ms`에 못 미친다.

## 빌드 및 재현 방법

```bash
cd m6-arch-bench
make all check_py

# 클린 재측정 (GUI 앱 종료 후 macOS Terminal.app 권장)
./build/cpu_tiers_bench --full --suite all --out-dir results --tag clean
./build/roofline_cpu_bench --full --suite all --out-dir results --tag clean
./build/roofline_gpu_bench --full --out-dir results --tag clean
./build/coexec_bench --full --out-dir results --tag clean
python3 analysis/analyze_results.py --results-dir results --tag clean --out-dir results
```

- **오프라인 Metal 컴파일러 불필요**: CommandLineTools 환경에서 런타임 `newLibraryWithSource:`로 MSL 커널을 컴파일합니다.
- **선택적 하드웨어 카운터 검증**: macOS `Terminal.app`에서 아래 한 줄을 실행하면 `powermetrics -f plist`와 벤치마크를 동시 수집하고 요약 JSON을 생성합니다(`.plist`는 `.gitignore`로 제외).
  ```bash
  ./m6-arch-bench/scripts/collect_powermetrics.sh pm_v3
  ```

## 알려진 한계 및 미검증 항목
- 기본 비특권 CSV/JSONL 행의 `freq_mhz` / `power_mw`는 `N/A`(`null`)로 유지되며, 하드웨어 실측치는 별도 `sudo powermetrics` 동시 수집 리포트([powermetrics_validation_pm_v3.md](m6-arch-bench/results/powermetrics_validation_pm_v3.md))로 분리 검증함.
- `powermetrics` 500 ms 샘플링 주기 특성상 1~3 ms 단발 커널의 단독 평균 전력은 분리되지 않으므로 `GF/s/W`는 `N/A`로 둠.
- `v2`/`v3`/`pm_v3` 실행은 GUI 상주 프로세스 상태에서 수행되었으며(`v3`/`pm_v3`는 `git_commit=ee503a0`, `git_dirty=true`), `par6_ui` 6T 동시 실행 시 `8 MB` 급등(`~84 ns`)은 6T 합산 `48 MB` 공유 L2 압박과 DTLB 경합이 혼재된 결과임.
