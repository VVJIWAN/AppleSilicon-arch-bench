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
- 메타데이터 출처: `v2` CSV/JSONL의 `git_commit=5289f69`, `ac_power=AC Power`, `low_power_mode=0`, `vm.swapusage` 시작·종료 `0.38 / 1024.00 MB` (`swaps=0`, 발열 경고 없음)

![Apple M6 Unified Memory Roofline (v2)](m6-arch-bench/results/roofline_v2.png)

![Apple M6 6-Thread S/P/E Cache Fingerprint (v2)](m6-arch-bench/results/cache_tiers_v2.png)

### 1. 통일 메모리 Roofline (CPU NEON · Accelerate · Metal GPU)
- **DRAM 대역폭 수렴 (128 MB/배열)**: CPU STREAM 최대 **`142.81 GB/s`** (`stream_scale`, 2T) vs Metal GPU STREAM 최대 **`148.88 GB/s`** (`gpu_stream_triad`, `GPU_TS`).
- **연산 피크**:
  - CPU NEON FP32 FMA (12T): **`611.93 GFLOP/s`**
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

### 3. Accelerate (`cblas_sgemm`) 공유 행렬 유닛 직렬화
- `BLASSetThreading(BLAS_THREADING_MULTI_THREADED)`의 `eff_cpu_threads` (`getrusage`)는 `N=1024~4096`에서 최대 **`1.95~1.99`**로 제한됨 (`2105~2184 GFLOP/s`).
- `SINGLE_THREADED` 설정 후 `T=1→12`개 독립 `cblas_sgemm`(`N=1024`)을 동시 실행해도(`eff_cpu_threads=1.94→11.00`), 합산 처리량은 **`2150.6 → 2273.1 (2T) → 1618.6 (6T) → 1387.6 GFLOP/s (12T)`**로 포화·감소해 코어별 독립 벡터 유닛이 아닌 공유 매트릭스 가속 자원 경합 양상을 보임.

### 4. 비단조 L1D/L2 계층 지문 & QoS 격리 (`cpu_tiers_bench` `v2`)
- **무할당 6-스레드 동시 배리어 (`parallel_tier_fingerprint`)**:
  - `par6_ui_t0,t2,t3,t5` (4/6): **`64 KB` L1D 초과 급등** (`80 KB` `2.42~4.19 ns`, `Performance` 후보).
  - `par6_bg_t1..t5` (5/6): **`10.4~10.5 GFLOP/s`**, **`96 KB` L1D 초과 급등** (`96 KB` `5.58~5.65` → `112 KB` `14.83~15.68 ns`, `Efficiency` 후보).
  - `par6_bg_t0` (1/6): **`112.1 GFLOP/s`**, **`128 KB` L1D 초과 급등** (`160 KB` `2.41 ns`, `20 MB` L2 급등 — 유휴 여유 시 1개 스레드 기회적 배치).
- **간섭 원인 분해 (`USER_INTERACTIVE` 1T 전경)**:
  - `bg_e6_stream` (`BACKGROUND` 6T 스트리밍): `32KB~4MB` 변화 `-0.6% ~ +1.4%`, `16MB` `+10.7%`.
  - `bg_p4_stream` (`USER_INITIATED` 4T 스트리밍): `80KB` `+71.2%`, `16MB` **`7.43 → 166.14 ns (+2135.7%)`**, `32MB` `31.57 → 165.88 ns (+425.5%)`.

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
- **선택적 하드웨어 카운터 검증**: `sudo powermetrics --samplers cpu_power,gpu_power -i 200 -f plist -o results/pm.plist` 실행 후 `python3 analysis/parse_powermetrics.py --input results/pm.plist`로 파싱할 수 있습니다.

## 알려진 한계 및 미검증 항목
- `sudo powermetrics` 미실행 상태이므로 `freq_mhz` / `power_mw` / 실제 클러스터 거주율은 모든 결과 파일에서 `N/A`(`null`)입니다.
- `v2` 실행은 `git_commit=5289f69` / `git_dirty=true` 및 GUI 상주 프로세스 상태에서 수행된 단발 실행이며, 장시간(3~5분+) 열 스로틀링과 다중 프로세스 재시작 분산(CV)은 미검증입니다.
- `par6_ui` 6개 동시 실행 시 `8 MB`에서 지연시간이 일제히 `~84 ns`로 상승한 현상은 6개 스레드 합산 `48 MB`의 공유 L2 압박과 DTLB 경합이 혼재된 결과로, 순수 단일 코어 L2 경계는 `occ0_ui` / 단일 스레드 곡선을 기준으로 해석해야 합니다.
