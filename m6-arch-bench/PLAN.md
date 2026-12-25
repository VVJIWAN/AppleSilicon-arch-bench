# `m6-arch-bench` 실험 설계 및 방법론 (`PLAN.md`)

Apple M6(32GB 통일 메모리, macOS 27.3.1) 3-계층 비대칭 CPU 토폴로지(`Super` / `Performance` / `Efficiency`)와 통일 메모리 Roofline 특성을 측정하기 위한 벤치마크 설계서다. 본 문서는 **사전 확인된 사실**, **측정 기반 추론 규칙**, **설계 가정**, **미검증/한계 범위**를 분리해 기술한다.

---

## 1. 사전 확인된 하드웨어 및 도구체인 토폴로지 (`sysctl` 실측)

시작 시점에 `sysctl`, `pmset`, `clang`, `python3`로 직접 확인한 값:

| 항목 | 실측값 | 비고 |
| --- | --- | --- |
| SoC (`machdep.cpu.brand_string`) | `Apple M6` | `hw.cpufamily=1829554956`, `hw.cpusubfamily=2` |
| OS (`kern.osproductversion`) | `27.3.1` | `arm64-apple-darwin27.3.0` |
| 통일 메모리 (`hw.memsize`) | `34,359,738,368` B (32 GiB) | `hw.memsize_usable=33,743,880,192` B |
| 논리/물리 코어 (`hw.ncpu`) | `12` (`hw.nperflevels=3`) | SMT 없음 (`physicalcpu == logicalcpu`) |
| 캐시라인 / 타임베이스 | `128` B / `24,000,000` Hz | `mach_timebase_info`로 ns 환산 |
| `perflevel0` (`Super`) | `2` cores, L1I=`192` KB, L1D=`128` KB, L2=`20` MB | `cpusperl2=2`, `sharesl2=2` |
| `perflevel1` (`Performance`) | `4` cores, L1I=`128` KB, L1D=`64` KB, L2=`20` MB | `cpusperl2=4`, `sharesl2=1` |
| `perflevel2` (`Efficiency`) | `6` cores, L1I=`160` KB, L1D=`96` KB, L2=`8` MB | `cpusperl2=6`, `sharesl2` 키 미노출 (`N/A`) |
| 컴파일러 / 프레임워크 | Apple clang `21.0.0` (CommandLineTools) | `Metal`, `MPS`, `Accelerate` 링크 가능 |
| 오프라인 Metal 컴파일러 | `xcrun metal` 미설치 | MSL 커널은 런타임 `newLibraryWithSource:`로 컴파일 |
| 분석 환경 | Python `3.12.16`, `numpy 2.5.5`, `matplotlib 3.11.2` | |

> **핵심 토폴로지 단서 (비단조적 L1D 크기)**:
> M6의 L1D 캐시 크기가 성능 계층 순으로 단조롭지 않다:
> **Performance (`64 KB`) < Efficiency (`96 KB`) < Super (`128 KB`)**.
> 또한 L2는 **Efficiency (`8 MB`) vs Super/Performance (`20 MB`)**로 갈린다.
> 따라서 Pointer Chasing 지연시간 곡선의 L1D/L2 계단 경계와 단일 스레드 연산 처리량/지연시간을 결합하면 `sudo powermetrics` 없이도 계층 배치를 강하게 추론할 수 있다.

---

## 2. macOS 스케줄링 제약 및 계층 배치 추론(Triangulation) 방법론

macOS Apple Silicon 환경은 Linux의 `taskset`/`sched_setaffinity` 같은 하드웨어 코어 고정을 지원하지 않는다(`THREAD_AFFINITY_POLICY`도 P/E/S 클러스터 지정 용도로 보장되지 않음). 본 프로젝트는 어떤 스레드도 "특정 코어에 고정됐다"고 가정하지 않는다.

대신 새 `pthread`에서 `pthread_set_qos_class_self_np(qos, 0)`으로 5가지 QoS 힌트를 적용하고, **`sudo powermetrics` 없이도 아래 3가지 독립 신호를 교차 검증(Triangulation)**한다.

| QoS 클래스 | 상수 | 역할(스케줄러 힌트) |
| --- | --- | --- |
| `USER_INTERACTIVE` | `QOS_CLASS_USER_INTERACTIVE` | 최고 우선순위(반응성 작업, S 우선 배치 기대) |
| `USER_INITIATED` | `QOS_CLASS_USER_INITIATED` | 사용자 요청 계산 작업 |
| `DEFAULT` | `QOS_CLASS_DEFAULT` | 기본 우선순위 |
| `UTILITY` | `QOS_CLASS_UTILITY` | 장기 실행 백그라운드성 유틸리티 |
| `BACKGROUND` | `QOS_CLASS_BACKGROUND` | 최저 우선순위(E 클러스터 제한 배치 기대) |

### 3-신호 교차 추론 규칙 (`analysis/analyze_results.py`)
1. **캐시 경계 지문 (`cache_pointer_chase`, 16 KB ~ 32 MB)**:
   - 128 B 캐시라인 단위 슬롯에 결정적 시드의 **Sattolo 단일 순환 랜덤 순열**을 적용해 공간 프리페처를 억제한다.
   - 기준선은 모든 계층의 L1D에 들어가는 `≤64 KB` 구간의 최댓값이다. 기준선 대비 `ns_per_hop`이 `1.45x` 이상 처음 뛰는 작업셋으로 **L1D 경계만** 판정한다:
     - `80 KB` 급등 → `Performance` 후보
     - `96~112 KB` 급등 → `Efficiency` 후보
     - `128~192 KB` 급등 → `Super` 후보
     - 급등 후 `256 KB` 이내에서 임계값 아래로 다시 내려가면 `Ambiguous` (계층 간 이동)
   - L2 급등(`4 MB` 대비 `>= 12 MB`에서 `1.35x` 이상)은 참고로만 표기하고 판정에 쓰지 않는다. `4 MB` 기준선으로는 8 MB L2 경계를 분리할 수 없다.
   - 참고: 단일 스레드 측정 중 OS가 스레드를 클러스터 간 마이그레이션하면 중간 형태/높은 IQR이 나타날 수 있으므로 IQR을 반드시 병기한다.
2. **단일 스레드 연산 비율 (`single_dep_latency`, `single_indep_throughput`)**:
   - `USER_INTERACTIVE` 기준 `1.00x` 정규화.
   - 직렬 의존성(`dep_fp32_fma`, `dep_int_shiftxor`) 지연시간은 주로 클럭 주파수/파이프라인 레이턴시 차이를, 12-way 독립 스트림(`indep_fp32_fma` NEON, `indep_int64_alu`) 처리량은 실행 유닛 폭 × 클럭 차이를 반영한다.
3. **스레드 수 스윕 변곡점 (`thread_sweep`, `T ∈ {1, 2, 3, 4, 6, 8, 10, 12}`)**:
   - `USER_INTERACTIVE`에서 `T=1→2` (S 2코어), `T=3→6` (P 4코어 유입), `T=7→12` (E 6코어 유입) 구간의 한계 처리량 기울기(`ΔGFLOP/s / Δthreads`) 감소로 **S → P → E spillover** 변곡점을 확인한다.
   - `BACKGROUND`에서 `T=6` 이후 포화 여부를 확인해 E-클러스터 격리 동작을 점검한다.

선택적으로 `sudo powermetrics --samplers cpu_power,gpu_power -f plist` 권한이 있는 환경에서는 `analysis/parse_powermetrics.py`로 클러스터 거주율·평균 주파수(MHz)·전력(mW)을 파싱해 위 추론과 교차 검증할 수 있다. 기본 실행에서는 해당 필드를 **`N/A` (CSV/MD) / `null` (JSON/JSONL)**로 남긴다.

---

## 3. 실험 매트릭스

### 3.1 `cpu_tiers/cpu_tiers_bench.c`
1. **Exp 1A `single_dep_latency`**: 5개 QoS × {`dep_fp32_fma`, `dep_int_shiftxor`}. 컴파일러 LCG 거듭제곱 축약 방지를 위해 정수 체인은 `x ^= (x >> 31); x += addend;` 형태와 volatile-loaded 입력·출력 sink를 사용한다.
2. **Exp 1B `single_indep_throughput`**: 5개 QoS × {`indep_fp32_fma` (12x `float32x4_t` `vfmaq_f32`), `indep_int64_alu` (12x `uint64_t` shift-xor-add)}.
3. **Exp 1C `cache_pointer_chase`**: 5개 QoS × 20개 작업셋 (`16KB, 32KB, 48KB, 64KB, 80KB, 96KB, 112KB, 128KB, 160KB, 192KB, 256KB, 512KB, 1MB, 4MB, 8MB, 12MB, 16MB, 20MB, 24MB, 32MB`). 128B 정렬/스트라이드, 16x unrolled pointer chase.
4. **Exp 1D `thread_sweep`**: 4개 QoS (`USER_INTERACTIVE`, `DEFAULT`, `UTILITY`, `BACKGROUND`) × `T ∈ {1, 2, 3, 4, 6, 8, 10, 12}`. QoS 적용 후 원자적 ready/start 배리어로 동시 출발시켜 `total_gflops`와 `max_thread_ms`를 측정.
5. **Exp 1E `mixed_interference`**:
   - 전경(victim): `USER_INTERACTIVE` 1스레드·2스레드 × {`dep_fp32_fma`, `indep_fp32_fma`, `chase_16mb`}.
   - 배경(aggressor): `bg_none`, `bg_e6_compute` (`BACKGROUND` 6T), `bg_e6_stream` (`BACKGROUND` 6T × 64MB 스트리밍), `bg_p4_compute` (`USER_INITIATED` 4T), `bg_p4_stream` (`USER_INITIATED` 4T × 64MB 스트리밍).
   - 계산 배경 vs 스트리밍 배경을 분리해 스케줄러 경합과 공유 L2/SLC/DRAM 대역폭 경합을 구분한다.

### 3.2 `roofline/` (CPU & Metal GPU 통일 메모리 Roofline)
공통 CSV/JSONL 스키마:
`run_id,timestamp,mode,backend,kernel,qos,threads,problem_size,bytes_per_iter,flops_per_iter,arithmetic_intensity,time_median_ms,time_iqr_ms,bandwidth_median_gbps,bandwidth_iqr_gbps,gflops_median,gflops_iqr,git_commit,git_dirty,ac_power,low_power_mode,swap_used_start_mb,swap_used_end_mb,freq_mhz,power_mw`

1. **CPU (`roofline/roofline_cpu_bench.c`, `-O2 -DACCELERATE_NEW_LAPACK -framework Accelerate`)**:
   - STREAM-style 대역폭(`copy`, `scale`, `add`, `triad`) × `threads ∈ {1, 2, 6, 12}` (`smoke`: 32 MB/배열, Triad 총 96 MB > L2 합; `full`: 128 MB/배열, Triad 총 384 MB).
   - NEON `vfmaq_f32` 레지스터 상주 FP32 커널 × `threads ∈ {1, 2, 6, 12}`: `neon_fp32_fma_peak_dyn`(24-스트림, 동적 작업 분배)이 피크이고, `neon_fp32_fma_peak`(12-스트림, 스레드당 고정 작업량)은 가장 느린 코어에 묶인 하한이다.
   - Accelerate `cblas_sgemm` (`smoke`: `N ∈ {256, 512, 1024}`; `full`: `N ∈ {256, 512, 1024, 2048, 4096}`). 필요 시 `--veclib-threads <k>`로 `VECLIB_MAXIMUM_THREADS`를 첫 BLAS 호출 이전에 설정 가능.
2. **Metal GPU (`roofline/roofline_gpu_bench.m`, `-O2 -fobjc-arc -framework Metal -framework MetalPerformanceShaders`)**:
   - `MTLResourceStorageModeShared` 버퍼에서 런타임 컴파일 MSL(`float4`) `gpu_stream_copy`, `gpu_stream_triad` 대역폭 측정.
   - `MPSMatrixMultiplication` FP32 GEMM (`smoke`: `N ∈ {512, 1024, 2048}`; `full`: `N ∈ {512, 1024, 2048, 4096}`).
   - `cmdBuf.GPUEndTime - cmdBuf.GPUStartTime` GPU 하드웨어 타임스탬프를 우선 사용(미지원·0일 경우 wall-clock fallback 및 표준 출력에 표시), 결과 버퍼 샘플 `isfinite()` 검사로 무효 실행/최적화를 방지.

---

## 4. 재현성·측정 위생(Hygiene) 프로토콜

- **타이머**: `mach_absolute_time()` + `mach_timebase_info()` (128-bit 정수 연산으로 오버플로 방지).
- **통계**: `--smoke`(워밍업 2회, 측정 5회), `--full`(워밍업 5회, 측정 15회). 예외: `coexec_bench`는 `smoke` 1/3회·`full` 3/9회, Exp 1H `parallel_tier_fingerprint`는 `smoke` 1/3회·`full` 2/7회. 평균 대신 **중앙값(`median`)**과 **사분위범위(`iqr = Q3 - Q1`)**, `min`, `max`를 기록.
- **DCE 방지**: `volatile` 전역 싱크와 `__asm__ volatile("" : "+r"(v) :: "memory")` 배리어 병용.
- **메타데이터 스냅샷**: 모든 실행에 `timestamp`(ISO-8601), `run_id`, `mode`, `git_commit`/`git_dirty`(비-git 디렉터리 시 `N/A`), `ac_power`, `low_power_mode`, `sysctl` 토폴로지 전체, `vm.swapusage` 시작·종료 스냅샷(`swap_used_start_mb`, `swap_used_end_mb`) 포함.
- **결측치 원칙**: 미측정 항목(`freq_mhz`, `power_mw`, `perflevel2.sharesl2` 등)을 절대 `0`으로 채우지 않고 CSV/MD에는 `N/A`, JSON/JSONL에는 `null`로 기록.

---

## 5. 한계점 및 미검증 범위

1. **하드웨어 카운터 부재**: `sudo powermetrics` 미실행 상태에서는 실제 코어 거주율, 클럭 주파수(MHz), 클러스터/GPU 전력(mW), 열 스로틀링 진입 시점을 직접 관측하지 못한다.
2. **메모리 트래픽 회계 가정**: STREAM의 명목 바이트 수(`copy`/`scale`: 2×array, `add`/`triad`: 3×array)는 Apple Silicon 캐시 라인 Write-Allocate 및 SLC(System Level Cache) 적중률에 따른 실제 DRAM 트래픽과 차이가 날 수 있다.
3. **Accelerate 내부 백엔드**: `cblas_sgemm`은 NEON 벡터 유닛 외에 Apple Matrix Coprocessor(AMX)를 사용할 수 있으므로, `neon_fp32_fma_peak` 수치와 `accelerate_sgemm` 수치를 동일 파이프라인 한계로 해석하면 안 된다.
4. **스모크 테스트 한계**: `--smoke` 모드는 실행 가능성과 파이프라인 검증(10~30초)용이므로, 통계적 수렴·장시간 열 안정성(thermal steady-state)·대형 행렬(`N=4096`)·대형 스트림 버퍼(`128MB`/배열) 결과는 `--full` 본 실험 실행 전까지 **미검증**이다.
5. **macOS TLB 및 백그라운드 데몬 노이즈**: `cache_pointer_chase` 대형 작업셋(16~32MB)에서는 16KB 페이지 기준 1,024~2,048 페이지를 순회하므로 L2 지연시간과 DTLB 미스 비용이 섞일 수 있다. 또한 GUI/시스템 데몬 활동에 따른 미세한 간섭은 통제되지 않는다.

---

## 6. 확장 실험 설계 (Phase 2: `full_ext`, 추가 실험 1~4)

초기 `--full` 실측에서 확인된 공백을 해소하기 위해 다음 4가지 확장 실험을 추가한다.

### 6.1 Exp 1F `occupancy_tier_probe` (`cpu_tiers/cpu_tiers_bench.c`)
유휴 상태에서 단일 스레드 `BACKGROUND`까지 `Super`(128KB L1D)에 기회적 배치되는 현상을 우회해 `Performance`(64KB L1D, 20MB L2)와 `Efficiency`(96KB L1D, 8MB L2) 단독 지문을 포착한다.
- 레지스터 상주(메모리 접근 0회) `USER_INTERACTIVE` NEON FMA 스피너 `K`개를 `5 ms` 선행 안정화시킨 뒤 프로브 스레드로 직렬/독립 연산 및 `16KB~32MB` 포인터 체이싱 수행:
  - `occ0_ui`: `K=0`, 프로브=`USER_INTERACTIVE` (`Super` 기준)
  - `occ2ui_init`: `K=2`, 프로브=`USER_INITIATED` (`Performance` 표적)
  - `occ2ui_def`: `K=2`, 프로브=`DEFAULT`
  - `occ2ui_bg`: `K=2`, 프로브=`BACKGROUND` (P 유휴 시 E 직행 여부 판별)
  - `occ6ui_util`: `K=6`, 프로브=`UTILITY` (`Efficiency` 표적)

### 6.2 Exp 1G `interference_breakdown` (`cpu_tiers/cpu_tiers_bench.c`)
`bg_p4_stream` 하 전경 `USER_INTERACTIVE` `chase_16mb` 급등(+2044%)의 원인을 스케줄러 강등과 캐시/DRAM 경합으로 분해한다.
- 배경(`bg_none`, `bg_p4_compute`, `bg_p4_stream`, `bg_e6_stream`) 하에서 전경 1T 포인터 체이싱 작업셋 8종(`32KB, 64KB, 80KB, 112KB, 256KB, 4MB, 16MB, 32MB`) 측정.
- `32KB`(전 계층 L1D 적중), `80KB`(P 코어 강등 시 미스, S 코어면 적중), `4MB`(L2 적중), `16MB`/`32MB`(L2/SLC/DRAM 경합) 변화 패턴 비교.

### 6.2b Exp 1H `parallel_tier_fingerprint` (`cpu_tiers/cpu_tiers_bench.c`)
- 6개 스레드가 사용자 공간 스핀 배리어로 동기화된 채 `indep_fp32_fma`와 작업셋 15종(`32KB~24MB`) 포인터 체이싱을 동시에 수행한다. 스레드마다 별도 24 MB 버퍼를 쓴다.
- 그룹: `par6_ui` (`USER_INTERACTIVE`), `par6_bg` (`BACKGROUND`). 코어 고정은 없으므로 측정 중 계층 간 이동이 섞일 수 있다.

### 6.3 Exp 3A/3B Accelerate(AMX 추정) 스케일링 & GPU 순수 ALU/FP16 피크
- **Exp 3A (`roofline/roofline_cpu_bench.c --suite accel_scale`)**:
  - `BLASSetThreading(BLAS_THREADING_MULTI_THREADED)` vs `SINGLE_THREADED` 비교 및 `getrusage(RUSAGE_SELF)` 기반 실효 CPU 스레드 수(`eff_cpu_threads = Δ(ru_utime+ru_stime)/Δwall`) 기록.
  - 점유 스피너 기반 단일 스레드 `cblas_sgemm` (`N=1024, 2048`) 계층별 측정 (`occ0_ui`, `occ2ui_init`, `occ2ui_bg`, `occ6ui_util`).
  - `SINGLE_THREADED` 설정 후 `T ∈ {1, 2, 3, 4, 6, 8, 12}` 동시 독립 `cblas_sgemm` 실행으로 확장성 측정. `N=1024`(12 MB/스레드)에 `N=256`, `512`를 대조군으로 두어 행렬 유닛 포화와 작업셋 효과를 분리한다. 설정은 스레드 로컬이므로 워커 안에서 호출한다.
  - `_st` 행의 `eff_cpu_threads`는 스피너가 없으면 프로세스 CPU 시간, 있으면 호출 스레드 CPU 시간 기준이다(후자는 BLAS 보조 스레드를 볼 수 없음).
- **Exp 3B (`roofline/roofline_gpu_bench.m`)**:
  - 런타임 MSL 커스텀 커널 `gpu_fp32_fma_peak`, `gpu_fp16_fma_peak` 추가(8x `float4`/`half4` 레지스터 상주 FMA).
  - `MPSDataTypeFloat16` `mps_hgemm` 추가(`N=512..4096`).

### 6.4 Exp 2A/2B/2C 통일 메모리 CPU ↔ GPU 동시 경합 (`roofline/coexec_bench.m`)
- **Exp 2A `dual_stream_bw`**: 분리된 256MB×3 CPU 배열(`full`, 스레드별 비중첩 분할; `smoke` 32MB)과 GPU `MTLResourceStorageModeShared` 버퍼를 동일 `[t0, t1]` 벽시계 창에서 동시 Triad 스트리밍(`cpu_bw + gpu_bw` 합산 상한 및 배분율 측정).
- **Exp 2B `gpu_bg_vs_cpu_fg`**: GPU 백그라운드(`none`, `gpu_stream_triad`, `mps_sgemm_fp32`) 연속 실행 중 전경 CPU `USER_INTERACTIVE` 연산 및 `4MB/16MB/32MB` 체이싱 지연시간 측정.
- **Exp 2C `cpu_bg_vs_gpu_gemm`**: CPU 백그라운드(`none`, `UI 2T`, `UI 6T`, `BG 6T` 스트리밍) 중 GPU `mps_sgemm`(`N=2048, 4096`) 처리량 저하율 측정.

---

## 7. 재현성 검증 및 장시간 열/전력 예산 분리 설계 (Phase 3: `v3`)

### 7.1 독립 반복 재현성 (`N=3` CV%)
- 클린 소스 커밋(`git_status -uno`)에서 `--suite all` 전체 4개 바이너리를 독립 프로세스로 3회(`v3_r1`, `v3_r2`, `v3_r3`) 연속 실행한다.
- **실제 이행**: `v3_r1~r3`는 `git_dirty=true`에서 실행되어 클린 커밋 조건을 지키지 못했다. 이후 커밋 `8351f54`(`git_dirty=false`)에서 `v4_r1~r3`로 다시 측정했다. 7.2의 열 부하는 9절의 교차 설계로 대체해 다시 측정했다.
- [analyze_reproducibility_and_thermal.py](analysis/analyze_reproducibility_and_thermal.py)로 28개 핵심 지표의 `mean`, `median`, `std`, `cv_pct`를 산출한다.

### 7.2 180초 3-페이즈 열 정상 상태 & SoC 전력 공유 (`roofline/thermal_sustained_bench.m`)
1. `cpu_12t_neon_solo` (60초): CPU 12T 레지스터 상주 NEON FP32 FMA (DRAM 접근 0회).
2. `gpu_mps_fp32_solo` (60초, 5초 쿨다운 후): GPU 더블버퍼 `MPSMatrixMultiplication` (`N=2048`, FP32).
3. `soc_combined_cpu12t_gpu` (60초, 5초 쿨다운 후): CPU 12T 레지스터 FMA + GPU `N=2048` FP32 GEMM **동시** 연속 실행.
   - CPU 스레드가 메모리를 건드리지 않으므로 Phase 3의 단독 대비 처리량 저하에서 CPU발 메모리 경합은 배제된다. 다만 열/전력 예산 공유로 단정하려면 페이즈 순서 교차, 반복, 동시 전력 로그가 필요하다.

### 7.3 선택적 하드웨어 카운터 검증 (`scripts/collect_powermetrics.sh`)
- 비대화형 환경에서는 `sudo powermetrics`를 자동 실행하지 않고 `freq_mhz`/`power_mw`를 `N/A`(`null`)로 유지한다.
- 사용자가 `Terminal.app`에서 [scripts/collect_powermetrics.sh](scripts/collect_powermetrics.sh)를 직접 실행하면 `powermetrics -f plist`와 벤치마크를 동시 수집하고 파싱 요약 JSON을 생성한다(`.plist`는 `.gitignore`로 제외).

---

## 8. SGEMM 다중 스레드 급락 원인 분리 (Phase 4: `sgemm_footprint`)

당시 README의 관측(`N=1024`에서만 다중 스레드 합산 처리량이 급락)은 원인이 미규명이다. 아래 가설과 판정 기준은 **본 측정 전에** 정했으며, `--smoke`는 결과를 미리 보지 않도록 문제 구간 밖의 `N=256, 512`만 실행한다.

### 8.1 요인
- `N ∈ {512, 640, 768, 896, 1008, 1024, 1040, 1152, 1280}`, `T ∈ {1, 2, 3, 4, 6}` (`USER_INTERACTIVE`, 워커별 `SINGLE_THREADED`).
- `layout`:
  - `private`: 스레드마다 A, B, C를 따로 둔다 (기존 실험과 동일, 데이터 `3·T·N²·4` B).
  - `shared_ab`: 모든 스레드가 A, B를 공유하고 C만 따로 둔다 (데이터 `(2+T)·N²·4` B).
  - `padded`: `private`와 같되 `lda = N + 32` (128 B 추가)로 행 간격을 바꾼다.
- 셀마다 스레드당 연산량을 `N=1024` 4회분에 가깝게 맞춘다. 라운드마다 전체 셀을 새 순서로 섞어 시간에 따른 드리프트가 특정 셀에 몰리지 않게 한다. 시간 측정 전에 워커마다 1회 예열한다.

### 8.2 가설별 예측
| 가설 | `private` | `shared_ab` | `padded` |
| --- | --- | --- | --- |
| H1 용량 압박 | 급락이 `1152`, `1280`에서도 지속 | 같은 `N`, `T`에서 회복 | 회복 없음 |
| H2 주소 충돌 (2의 거듭제곱 `lda`) | `1024`에서만 급락, `1008`/`1040`은 정상 | 예측 없음 | `1024`에서 회복 |
| H3 BLAS 내부 버퍼/동기화 | 급락이 `1152`, `1280`에서도 지속 | 회복 없음 | 회복 없음 |

### 8.3 판정 기준 (`analysis/analyze_sgemm_footprint.py`)
- 지표: `R(N, layout, T) = 합산 처리량(T) / 합산 처리량(1)`. 반복 실행별로 계산하고 실행 간 중앙값을 쓴다.
- **급락**: `T=4`에서 `R < 0.70`. **회복**: `private`가 급락한 셀에서 해당 `layout`의 `R >= 0.85`. 그 사이는 **부분 회복**.
- 실행 3회 중 급락/회복 분류가 하나라도 엇갈리는 셀은 `불안정`으로 표기하고 판정에 쓰지 않는다.
- 예측이 정확히 하나의 가설과 맞을 때만 "부합"으로 적는다. 그 외에는 "미규명"을 유지한다. 부합도 하드웨어 카운터가 없으므로 확정이 아니다.

### 8.4 결과 (`fp_r1~r3`, 커밋 `11746c3`, `git_dirty=false`)
- **공식 판정: 미규명.** `private` `N=1024`, `T=4`의 `R`이 `0.71~0.76`("중간")이라 판정 전제인 급락이 성립하지 않았다. 기준은 결과를 본 뒤 바꾸지 않았다.
- 사후 관찰(확증 아님): `N=1152`, `1280`에서는 3회 모두 `private` 급락, `padded` 급락, `shared_ab` 정상으로 H1의 예측 패턴과 같고 H2, H3의 예측과는 어긋난다.
- 설계의 약점: `R`은 1T로 나누는데, `N=1024`의 1T 자체가 2의 거듭제곱 `lda` 때문에 `12~14%` 느려 `R`이 크게 나왔다. 후속 확인은 이 손실이 없는 `N`(`1152`, `1280`)을 전제 조건으로 삼아 새 데이터로 해야 한다.

### 8.5 H1 확증 실험 (`--suite confirm`, 측정 전 고정)
- 8.4의 사후 관찰을 새 데이터로 검정한다. 이 절과 분석기의 `--confirm`은 측정 전에 커밋하며, `fp_r1~r3`는 판정에 쓰지 않는다.
- 셀: `N ∈ {512, 1152, 1216, 1280, 1408}` × `T ∈ {1, 2, 3, 4, 6}` × 3개 `layout`, 15라운드, 독립 프로세스 3회 (`fpc_r1~r3`). `N=1216`, `1408`은 처음 재는 크기다.
- **확증 조건** (`T=4`, 3회 **모두** 충족): `private` `R < 0.70`, `shared_ab` `R >= 0.85`, `padded` `R < 0.85`.
  - 주 판정: `N=1152`, `1280`. 보조 판정: `N=1216`, `1408`. 따로 보고한다.
  - 하나라도 어긋나면 "미확증"이다. 음성 대조군 `private` `N=512`가 한 번이라도 `R < 0.85`면 실험 전체가 무효다.
  - 결과와 관계없이 재실행하거나 실행을 골라내지 않는다. 예외는 전원 분리, 발열 경고, 스왑 증가, 프로그램 오류뿐이며, 이때는 이유를 적고 3회 전체를 다시 잰다.
- **해석 범위**: 확증되면 "스레드별 A, B를 따로 두어 생기는 메모리 작업셋 압박"이 급락의 원인이라는 예측을 지지한다. 막히는 계층(L2/SLC/DRAM)과 용량/대역폭의 구분은 이 실험으로 알 수 없다.

### 8.6 확증 결과 (`fpc_r1~r3`, 커밋 `ecfe7cc`, `git_dirty=false`)
- **주 판정(`N=1152`, `1280`)과 보조 판정(`N=1216`, `1408`) 모두 H1 예측 확증.** 12개 (크기 × 실행) 조합이 세 조건을 전부 만족했고, 음성 대조군 `N=512`도 통과했다(`R=1.13`).
- 제외하거나 다시 잰 실행은 없다. 전원 `AC Power`, 스왑 변화 없음, 발열 경고 없음.
- 막히는 계층과 용량/대역폭 구분은 여전히 미규명이다(8.5 해석 범위).

---

## 9. 동시 부하 GPU 저하 재검증 (Phase 5: `thermx`)

`thermal_v3`의 "CPU 12T와 동시 실행 시 GPU가 단독의 `75.9%`로 저하"는 1회·고정 순서·`git_dirty=true` 측정이고 원인이 미규명이다. 아래 기준은 **본 측정 전에** 정했다. 사전에 본 데이터는 `thermal_v3`와, 저장소에 넣지 않은 40초 예비 실행(약 `86%`), 조건당 3초 스모크 4회(`Q12` `0.940~0.957`, `Q11` `0.986~0.997`)다. 스모크는 열이 쌓이기 전에도 CPU 12T가 GPU 제출을 늦춰 약 `5%`의 즉시 손실을 만든다는 점을 보여 주므로, 저하 기준을 처음 초안의 `0.95`에서 `0.90`으로 높여 이 손실만으로는 "재현"이 되지 않게 했다. 이후 `sudo` 수집 시험(조건당 3초, 4회)에서도 `Q12` `0.928~0.946`, `Q11` `0.981~0.996`이었고 GPU 클럭은 단독과 거의 같았다(`1732~1733` 대 `1735 MHz`). 이 시험을 보고 바꾼 기준은 없다.

### 9.1 설계 (`thermal_sustained_bench --suite xover1..4`)
- 조건 4개, 각 60초, 사이 20초 냉각: `cpu12_solo`, `gpu_solo`, `comb12`(CPU 12T + GPU), `comb11`(CPU 11T + GPU, GPU 제출 스레드용 코어 1개를 남김).
- 4회 실행을 Williams 순서로 배치한다. 각 조건이 모든 위치에 한 번씩 오고, 다른 모든 조건 바로 뒤에 한 번씩 온다.
  - `r1`: cpu12, gpu, comb11, comb12 / `r2`: gpu, comb12, cpu12, comb11 / `r3`: comb12, comb11, gpu, cpu12 / `r4`: comb11, cpu12, comb12, gpu
- `powermetrics`(`cpu_power,gpu_power,thermal`, 1초 간격)를 동시에 기록한다. GPU 점유율은 Metal 명령 버퍼의 GPU 타임스탬프로 구한다.

### 9.2 지표 (실행별, 각 조건의 마지막 10초)
- `Q = GPU 처리량(comb) / GPU 처리량(gpu_solo)`의 중앙값 비. `Q12`는 `comb12`, `Q11`은 `comb11`.
- `F = GPU 클럭(comb12) / GPU 클럭(gpu_solo)`, `B = GPU 점유율(comb12) / GPU 점유율(gpu_solo)`의 평균 비.
- 기여율: `ln F / ln Q12` (클럭), `ln B / ln Q12` (점유율).

### 9.3 판정 기준 (`analysis/analyze_thermal_xover.py`)
- **P1 저하 재현**: 4회 **모두** `Q12 < 0.90`이면 "재현", 모두 `Q12 >= 0.90`이면 "재현 안 됨", 섞이면 "불안정". 크기는 4회 최소~최대로 보고한다.
- **P2 원인** (P1이 "재현"일 때만):
  - 클럭 저하: 4회 모두 `F <= 0.95`이고 클럭 기여율 `>= 0.5`.
  - 제출 지연: 4회 모두 점유율 기여율 `>= 0.5`이고 `Q11 - Q12 >= 0.5 x (1 - Q12)`.
  - 정확히 하나만 맞으면 그 원인에 "부합", 그 외에는 "미규명"이다.
- 전력 표본이 조건당 5개 미만이면 P2는 판정하지 않는다.
- 결과와 관계없이 재실행하거나 실행을 골라내지 않는다. 예외는 전원 분리, 스왑 증가, 프로그램 오류, 수집 중단뿐이며, 이때는 이유를 적고 4회 전체를 다시 잰다. 발열 경고는 이 실험의 관찰 대상이므로 제외 사유가 아니다.
- **해석 범위**: 클럭 저하로 판정돼도 전력 예산 때문인지 온도 때문인지는 구분하지 못한다. 전력과 `thermal_pressure`는 기술 통계로만 보고한다.

### 9.4 결과 (`thermx_r1~r4`, 커밋 `60ec171`, `git_dirty=false`)
- **P1: 재현** (`Q12` `0.780~0.800`, `Q11` `0.807~0.825`).
- **P2: GPU 클럭 저하에 부합** (`F` `0.794~0.834`, 클럭 기여율 `0.81~0.93`; 점유율 기여율 `0.08~0.19`). 전력 예산과 온도는 구분하지 못한다.
- 4회 모두 `AC Power`, 스왑 변화 없음, 조건당 전력 표본 8~9개. 제외하거나 다시 잰 실행은 없다.

### 9.5 사후에 발견한 제한: CPU 커널의 `+Inf` 포화
- 기존 `thermx` 실행의 CPU 커널은 S/P급 스레드에서 약 1초, 느린 E 코어 스레드에서는 더 늦게 `+Inf`로 포화했다. 따라서 9.4의 마지막 10초는 대부분 `+Inf` 연산 상태의 값이다. 유한값 커널 대비 CPU 전력, GPU 클럭, `Q12`의 변화는 **미검증**이다.
- 곱셈 상수를 `0.9999`로 바꿔 값이 `1~4`로 수렴하게 하고, 종료 시 유한값 검사를 넣었다. 1스레드 처리량은 두 커널이 같다(`106~108 GFLOP/s`).
- `sudo` 없이 두 커널을 `xover2` 순서로 1회씩 비교했으나 **판정에 쓰지 않는다**. 새 커널은 `Q12` `0.738`, `Q11` `0.673`, 기존 커널은 `0.785`, `0.800`이었지만, 기존 커널의 GPU 단독 처리량이 `thermx_r2`보다 `13%` 낮고 두 실행 모두 `comb11` GPU 점유율이 `0.99~1.00`에서 약 `0.95`로 떨어져 배경 부하에 오염됐다. 영향이 없다는 근거도, 있다는 근거도 되지 않는다.

### 9.6 유한값 커널 재측정 (`thermf_r1~r4`, 커밋 `65127e9`, `git_dirty=false`)
- 9.1의 설계와 9.3의 기준을 그대로 썼다. **P1: 재현** (`Q12` `0.757~0.777`, `Q11` `0.766~0.786`). **P2: GPU 클럭 저하에 부합** (`F` `0.779~0.800`, 클럭 기여율 `0.86~0.90`, 점유율 기여율 `0.19~0.21`). 따라서 두 판정은 `+Inf` 포화 때문에 생긴 것이 아니다.
- **저하 폭의 차이는 커널 탓으로 돌릴 수 없다.** 배경 부하가 달랐다. 부하가 없는 냉각 구간의 GPU 활성 비율이 `thermx` `1~2%`에서 `thermf` `24%`로, CPU 전력이 `0.06~0.12 W`에서 `1.8 W`로 늘었다. CPU 커널을 쓰지 않는 `gpu_solo`의 첫 5초 처리량도 약 `4850`에서 `4170 GFLOP/s`로 `14%` 낮다.
- 배경 부하는 9.3의 제외 사유가 아니므로 결과를 그대로 보고하고 다시 재지 않는다. `Q12`와 CPU 전력에 대한 커널 자체의 영향 크기는 여전히 **미검증**이다. 이를 재려면 유휴 상태 GPU 활성 비율을 시작 조건으로 정하고, 한 실행 안에서 두 커널을 번갈아 비교하는 새 실험이 필요하다.
