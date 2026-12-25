# `m6-arch-bench` 분석 요약 (`full`)

> **증거 구분 원칙**: 본 보고서는 실측 수치(CSV/JSON)와 캐시·처리량 지문 기반 **추론**을 분리한다. `sudo powermetrics` 미실행 시 주파수/전력/클러스터 거주율은 `N/A`로 유지한다.

## 1. 실행 환경 및 위생 메타데이터

- **SoC / OS**: `Apple M6` / macOS `27.3.1`
- **Topology**: `hw.ncpu=12`, `hw.nperflevels=3`, `cacheline=128B`, `tbfreq=24000000Hz` (`numer/denom=125/3`)
- **Run ID / Mode / Timestamp**: `cpu_tiers_full_20261225T121904Z` / `full` / `2026-12-25T12:19:04Z`
- **Git**: `commit=N/A`, `dirty=N/A`
- **Power**: `ac_power=AC Power`, `low_power_mode=0`
- **Swap (`vm.swapusage`)**: start `0.38 / 1024.00 MB` → end `0.38 / 1024.00 MB`
- **PMU (`freq_mhz` / `power_mw`)**: `N/A` / `N/A`

| Perflevel | Name | Cores | L1I | L1D | L2 | cpusperl2 | sharesl2 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `0` | `Super` | `2` | 192KB | 128KB | 20MB | `2` | `2` |
| `1` | `Performance` | `4` | 128KB | 64KB | 20MB | `4` | `1` |
| `2` | `Efficiency` | `6` | 160KB | 96KB | 8MB | `6` | `N/A` |

## 2. 단일 스레드 QoS 정규화 비교 (기준: `USER_INTERACTIVE = 1.00x`)

| Kernel | Unit | USER_INTERACTIVE | USER_INITIATED | DEFAULT | UTILITY | BACKGROUND |
| --- | --- | --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.656 (IQR 0.009, 1.00x) | 0.654 (IQR 0.003, 1.00x) | 0.653 (IQR 0.008, 1.00x) | 0.669 (IQR 0.009, 1.02x) | 0.652 (IQR 0.009, 0.99x) |
| `dep_int_shiftxor` | `ns_per_op` | 0.630 (IQR 0.005, 1.00x) | 0.631 (IQR 0.003, 1.00x) | 0.630 (IQR 0.007, 1.00x) | 0.643 (IQR 0.009, 1.02x) | 0.631 (IQR 0.004, 1.00x) |
| `indep_fp32_fma` | `gflops` | 113.876 (IQR 2.056, 1.00x) | 113.757 (IQR 2.133, 1.00x) | 111.588 (IQR 6.243, 0.98x) | 111.029 (IQR 2.828, 0.97x) | 113.062 (IQR 3.091, 0.99x) |
| `indep_int64_alu` | `gsteps_per_s` | 9.497 (IQR 0.122, 1.00x) | 9.489 (IQR 0.090, 1.00x) | 9.470 (IQR 0.145, 1.00x) | 9.111 (IQR 0.215, 0.96x) | 9.481 (IQR 0.101, 1.00x) |

## 3. 캐시 경계 지문 기반 계층 배치 추론 (Inferred, Not PMU Ground Truth)

| QoS | Inferred Tier (Heuristic) | Evidence (`ns_per_hop` step) | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 12MB | 24MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `USER_INTERACTIVE` | Super candidate (L1D<=128KB) | base=1.26ns, L1_jump=160KB, L2_jump=8MB | 1.26 | 1.26 | 1.26 | 1.26 | 1.26 | 1.26 | 2.43 | 6.74 | 7.35 | 19.07 |
| `USER_INITIATED` | Super candidate (L1D<=128KB) | base=1.26ns, L1_jump=160KB, L2_jump=8MB | 1.27 | 1.26 | 1.26 | 1.26 | 1.26 | 1.31 | 2.43 | 6.66 | 7.35 | 18.17 |
| `DEFAULT` | Super candidate (L1D<=128KB) | base=1.27ns, L1_jump=160KB, L2_jump=8MB | 1.26 | 1.26 | 1.26 | 1.26 | 1.26 | 1.32 | 2.42 | 6.74 | 7.37 | 19.33 |
| `UTILITY` | Super candidate (L1D<=128KB) | base=1.29ns, L1_jump=160KB, L2_jump=8MB | 1.29 | 1.30 | 1.32 | 1.27 | 1.27 | 1.31 | 2.43 | 6.82 | 7.42 | 20.44 |
| `BACKGROUND` | Super candidate (L1D<=128KB) | base=1.26ns, L1_jump=160KB, L2_jump=8MB | 1.26 | 1.29 | 1.29 | 1.29 | 1.29 | 1.34 | 2.46 | 6.76 | 7.35 | 19.24 |

## 4. 스레드 수 스윕 및 한계 기울기 (`thread_sweep`)

| QoS | T=1 | T=2 | T=3 | T=4 | T=6 | T=8 | T=10 | T=12 | Slope 1→2 | Slope 2→6 | Slope 6→12 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `USER_INTERACTIVE` | 113.9 | 215.6 | 243.6 | 318.9 | 405.2 | 463.8 | 505.4 | 568.1 | 101.7/T | 47.4/T | 27.2/T |
| `DEFAULT` | 111.0 | 209.0 | 242.7 | 318.6 | 436.2 | 461.8 | 511.2 | 591.6 | 98.0/T | 56.8/T | 25.9/T |
| `UTILITY` | 112.4 | 208.8 | 254.6 | 277.0 | 416.3 | 473.0 | 517.5 | 571.2 | 96.4/T | 51.9/T | 25.8/T |
| `BACKGROUND` | 109.9 | 118.3 | 124.0 | 129.3 | 141.8 | 149.4 | 154.9 | 161.6 | 8.3/T | 5.9/T | 3.3/T |

## 5. 혼합 부하/간섭 요약 (`mixed_interference`, 전경 `USER_INTERACTIVE`)

| FG Threads | Victim Kernel | Unit | bg_none | bg_e6_compute | bg_e6_stream | bg_p4_compute | bg_p4_stream |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `1` | `dep_fp32_fma` | `ns_per_op` | 0.66 | 0.66 (+0.3%) | 0.65 (-0.2%) | 0.74 (+13.2%) | 0.81 (+23.1%) |
| `1` | `indep_fp32_fma` | `gflops` | 113.80 | 113.49 (-0.3%) | 110.68 (-2.7%) | 105.57 (-7.2%) | 70.07 (-38.4%) |
| `1` | `chase_16mb` | `ns_per_hop` | 7.41 | 7.54 (+1.6%) | 7.84 (+5.8%) | 11.12 (+50.0%) | 158.97 (+2044.3%) |
| `2` | `dep_fp32_fma` | `ns_per_op` | 0.67 | 0.67 (+0.7%) | 0.67 (+0.8%) | 0.81 (+20.7%) | 0.81 (+21.1%) |
| `2` | `indep_fp32_fma` | `gflops` | 214.14 | 216.05 (+0.9%) | 215.67 (+0.7%) | 161.77 (-24.5%) | 162.29 (-24.2%) |
| `2` | `chase_16mb` | `ns_per_hop` | 9.24 | 8.12 (-12.2%) | 8.34 (-9.7%) | 9.45 (+2.3%) | 149.53 (+1518.4%) |

## 6. 통일 메모리 Roofline 요약 (CPU vs Metal GPU)

- Roofline 플롯: `roofline_full.png`
- CPU STREAM 최대 대역폭: `142.75 GB/s`
- Metal GPU STREAM 최대 대역폭: `150.71 GB/s`
- CPU NEON FP32 FMA 피크: `608.41 GFLOP/s`
- CPU Accelerate `cblas_sgemm` 최대: `2174.87 GFLOP/s` (내부 AMX 사용 가능)
- Metal GPU `MPSMatrixMultiplication` 최대: `4877.41 GFLOP/s`

| Backend | Kernel | Timer/QoS | Threads | Problem Size | AI (FLOP/B) | Time Med (ms) | BW Med (GB/s) | GFLOP/s Med | freq_mhz | power_mw |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `1` | `134217728` | `0.000000` | `2.298209` | `116.802021` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `2` | `134217728` | `0.000000` | `1.893958` | `141.732528` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `6` | `134217728` | `0.000000` | `1.938167` | `138.499653` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `12` | `134217728` | `0.000000` | `1.980834` | `135.516381` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `1` | `134217728` | `0.125000` | `2.253334` | `119.128126` | `14.891016` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `2` | `134217728` | `0.125000` | `1.880458` | `142.750041` | `17.843755` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `6` | `134217728` | `0.125000` | `1.940750` | `138.315319` | `17.289415` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `12` | `134217728` | `0.125000` | `1.973375` | `136.028609` | `17.003576` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `1` | `134217728` | `0.083333` | `3.111000` | `129.428860` | `10.785738` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `2` | `134217728` | `0.083333` | `3.039292` | `132.482560` | `11.040213` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `6` | `134217728` | `0.083333` | `3.167583` | `127.116853` | `10.593071` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `12` | `134217728` | `0.083333` | `3.113959` | `129.305872` | `10.775489` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `1` | `134217728` | `0.166667` | `3.189750` | `126.233462` | `21.038910` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `2` | `134217728` | `0.166667` | `2.939833` | `136.964645` | `22.827441` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `6` | `134217728` | `0.166667` | `3.110625` | `129.444463` | `21.574077` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `12` | `134217728` | `0.166667` | `3.037000` | `132.582543` | `22.097091` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `1` | `20000000` | `15000000.000000` | `17.058500` | `0.000008` | `112.553859` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `2` | `20000000` | `15000000.000000` | `17.794375` | `0.000014` | `215.798532` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `6` | `20000000` | `15000000.000000` | `23.874083` | `0.000032` | `482.531622` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `12` | `20000000` | `15000000.000000` | `37.869250` | `0.000041` | `608.409197` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `256` | `42.666667` | `0.019500` | `40.329846` | `1720.740103` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `512` | `85.333333` | `0.156333` | `20.121970` | `1717.074808` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `1024` | `170.666667` | `0.989458` | `12.716974` | `2170.363621` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `2048` | `341.333333` | `7.899250` | `6.371700` | `2174.873461` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `4096` | `682.666667` | `65.049417` | `3.094979` | `2112.839128` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_copy` | `GPU_TS` | `1` | `134217728` | `0.000000` | `1.781167` | `150.707658` | `0.000000` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_triad` | `GPU_TS` | `1` | `134217728` | `0.166667` | `2.688667` | `149.759428` | `24.959905` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `512` | `85.333333` | `0.061875` | `50.840056` | `4338.351440` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `1024` | `170.666667` | `0.446708` | `28.168071` | `4807.350753` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `2048` | `341.333333` | `3.522333` | `14.289292` | `4877.411533` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `4096` | `682.666667` | `29.615125` | `6.798100` | `4640.836513` | `N/A` | `N/A` |

## 7. 미검증 / 한계 항목

- 실제 클러스터 거주율, 클럭 주파수(MHz), 소비 전력(mW)은 `sudo powermetrics` 미실행으로 **미측정(`N/A`)**이다.
- STREAM 대역폭은 명목 트래픽 기준이며 Write-Allocate 및 SLC 적중률 보정이 포함되지 않았다.
- `smoke` 실행은 파이프라인 검증용 짧은 반복이므로 본 실험(`--full`)에서 통계적 수렴 및 열 안정성을 재검증해야 한다.
