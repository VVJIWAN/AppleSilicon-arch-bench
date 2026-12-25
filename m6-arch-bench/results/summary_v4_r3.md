# `m6-arch-bench` 분석 요약 (`v4_r3`)

> **증거 구분 원칙**: 본 보고서는 실측 수치(CSV/JSON)와 캐시·처리량 지문 기반 **추론**을 분리한다. `sudo powermetrics` 미실행 시 주파수/전력/클러스터 거주율은 `N/A`로 유지한다.

## 1. 실행 환경 및 위생 메타데이터

- **SoC / OS**: `Apple M6` / macOS `27.3.1`
- **Topology**: `hw.ncpu=12`, `hw.nperflevels=3`, `cacheline=128B`, `tbfreq=24000000Hz` (`numer/denom=125/3`)
- **Run ID / Mode / Timestamp**: `cpu_tiers_full_20261225T133845Z` / `full` / `2026-12-25T13:38:45Z`
- **Git**: `commit=8351f54`, `dirty=False`
- **Power**: `ac_power=AC Power`, `low_power_mode=0`
- **Swap (`vm.swapusage`)**: start `0.38 / 1024.00 MB` → end `0.38 / 1024.00 MB`
- **PMU (`freq_mhz` / `power_mw`)**: `N/A` / `N/A`

| Perflevel | Name | Cores | L1I | L1D | L2 | cpusperl2 | sharesl2 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `0` | `Super` | `2` | 192KB | 128KB | 20MB | `2` | `2` |
| `1` | `Performance` | `4` | 128KB | 64KB | 20MB | `4` | `1` |
| `2` | `Efficiency` | `6` | 160KB | 96KB | 8MB | `6` | `N/A` |

## 2. 점유 기반 계층 지문 포착 (`occupancy_tier_probe`, Exp 1F)

- 캐시 계층 곡선 플롯: `cache_tiers_v4_r3.png`

### 2.1 연산 지연시간/처리량
| Profile | Probe QoS | dep_fp32 (ns) | dep_int (ns) | indep_fp32 (GF/s) | indep_int64 (Gs/s) |
| --- | --- | --- | --- | --- | --- |
| `occ0_ui` | `USER_INTERACTIVE` | 0.652 (IQR 0.002) | 0.630 (IQR 0.004) | 108.912 (IQR 1.059) | 9.116 (IQR 0.048) |
| `occ2ui_init` | `USER_INITIATED` | 0.732 (IQR 0.056) | 0.667 (IQR 0.001) | 102.400 (IQR 19.197) | 8.802 (IQR 0.619) |
| `occ2ui_def` | `DEFAULT` | 0.722 (IQR 0.061) | 0.667 (IQR 0.002) | 107.732 (IQR 4.254) | 8.996 (IQR 0.038) |
| `occ2ui_bg` | `BACKGROUND` | 0.697 (IQR 0.061) | 0.667 (IQR 0.001) | 107.315 (IQR 18.909) | 8.849 (IQR 0.428) |
| `occ6ui_util` | `UTILITY` | 0.807 (IQR 0.086) | 0.672 (IQR 0.003) | 81.292 (IQR 26.445) | 8.832 (IQR 0.946) |

### 2.2 캐시 경계 지문 (`ns_per_hop`)
| Profile | Inferred Tier (Heuristic) | Evidence | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB | 32MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `occ0_ui` | Super candidate (L1D<=128KB) | base=1.26ns, L1_jump=160KB, L2_jump=20MB | 1.26 | 1.25 | 1.26 | 1.26 | 1.26 | 1.26 | 2.42 | 6.74 | 7.07 | 7.34 | 7.27 | 14.32 | 18.97 | 33.21 |
| `occ2ui_init` | Super candidate (L1D<=128KB) | base=1.34ns, L1_jump=160KB, L2_jump=20MB | 1.33 | 1.34 | 1.35 | 1.59 | 1.33 | 1.39 | 3.02 | 7.19 | 7.60 | 7.78 | 9.21 | 16.73 | 20.89 | 36.61 |
| `occ2ui_def` | Super candidate (L1D<=128KB) | base=1.34ns, L1_jump=160KB, L2_jump=20MB | 1.33 | 1.34 | 1.33 | 1.36 | 1.34 | 1.90 | 3.54 | 7.21 | 7.59 | 7.62 | 8.18 | 16.60 | 21.12 | 34.31 |
| `occ2ui_bg` | Super candidate (L1D<=128KB) | base=1.34ns, L1_jump=160KB, L2_jump=20MB | 1.33 | 1.34 | 1.34 | 1.33 | 1.35 | 1.39 | 2.56 | 7.15 | 7.64 | 7.81 | 9.26 | 16.35 | 20.96 | 37.99 |
| `occ6ui_util` | Ambiguous (non-monotonic: tier migration) | base=1.41ns, L1_jump=80KB, L2_jump=20MB | 1.34 | 1.41 | 2.56 | 2.68 | 4.70 | 1.40 | 3.11 | 7.25 | 7.84 | 7.79 | 8.81 | 17.61 | 19.82 | 35.47 |

### 2.3 동시 6-스레드 무할당 계층 지문 (`parallel_tier_fingerprint`, Exp 1H)

| Thread Label | QoS | indep_fp32 (GF/s) | Inferred Tier | L1/L2 Step | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `par6_bg_t0` | `BACKGROUND` | `109.9` | Super candidate (L1D<=128KB) | base=1.25ns, L1_jump=160KB, L2_jump=20MB | 1.25 | 1.25 | 1.25 | 1.25 | 1.25 | 1.30 | 2.41 | 6.78 | 7.87 | 7.16 | 7.43 | 10.29 | 24.01 |
| `par6_bg_t1` | `BACKGROUND` | `10.5` | Efficiency candidate (L1D<=96KB) | base=5.17ns, L1_jump=112KB, L2_jump=12MB | 5.17 | 3.86 | 5.20 | 5.48 | 13.98 | 15.85 | 18.67 | 63.24 | 118.86 | 143.12 | 144.91 | 139.06 | 135.10 |
| `par6_bg_t2` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.16ns, L1_jump=112KB, L2_jump=12MB | 5.16 | 3.98 | 5.23 | 5.46 | 14.41 | 16.51 | 19.75 | 85.07 | 122.31 | 147.52 | 141.21 | 139.22 | 134.02 |
| `par6_bg_t3` | `BACKGROUND` | `10.5` | Efficiency candidate (L1D<=96KB) | base=5.15ns, L1_jump=112KB, L2_jump=12MB | 5.15 | 3.96 | 5.17 | 5.26 | 14.30 | 16.40 | 18.82 | 93.51 | 120.93 | 146.21 | 141.25 | 138.40 | 133.96 |
| `par6_bg_t4` | `BACKGROUND` | `10.5` | Efficiency candidate (L1D<=96KB) | base=5.16ns, L1_jump=112KB, L2_jump=12MB | 5.16 | 3.72 | 5.24 | 5.47 | 14.94 | 17.11 | 19.06 | 88.05 | 120.50 | 146.73 | 141.42 | 138.55 | 134.16 |
| `par6_bg_t5` | `BACKGROUND` | `10.5` | Efficiency candidate (L1D<=96KB) | base=5.17ns, L1_jump=112KB, L2_jump=12MB | 5.16 | 3.70 | 5.19 | 5.44 | 15.47 | 16.77 | 18.84 | 94.08 | 120.59 | 149.52 | 144.21 | 140.49 | 137.85 |
| `par6_ui_t0` | `USER_INTERACTIVE` | `86.6` | Ambiguous (non-monotonic: tier migration) | base=1.36ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.36 | 2.49 | 3.60 | 2.36 | 1.44 | 4.48 | 7.62 | 77.56 | 79.65 | 87.33 | 87.61 | 87.23 |
| `par6_ui_t1` | `USER_INTERACTIVE` | `81.3` | Ambiguous (non-monotonic: tier migration) | base=1.35ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.35 | 2.17 | 1.54 | 2.72 | 3.22 | 4.59 | 7.99 | 83.38 | 80.63 | 87.60 | 87.57 | 87.25 |
| `par6_ui_t2` | `USER_INTERACTIVE` | `81.3` | Super candidate (L1D<=128KB) | base=1.35ns, L1_jump=128KB, L2_jump=12MB | 1.34 | 1.35 | 1.63 | 1.58 | 1.85 | 3.37 | 4.28 | 8.01 | 82.07 | 79.46 | 87.27 | 87.50 | 87.30 |
| `par6_ui_t3` | `USER_INTERACTIVE` | `88.5` | Ambiguous (non-monotonic: tier migration) | base=1.35ns, L1_jump=96KB, L2_jump=12MB | 1.34 | 1.35 | 1.35 | 3.55 | 1.66 | 2.11 | 5.71 | 7.32 | 80.79 | 79.65 | 87.22 | 87.37 | 87.31 |
| `par6_ui_t4` | `USER_INTERACTIVE` | `88.8` | Ambiguous (non-monotonic: tier migration) | base=1.34ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.34 | 4.15 | 3.05 | 1.36 | 1.73 | 2.75 | 8.02 | 81.63 | 79.69 | 87.49 | 87.60 | 87.24 |
| `par6_ui_t5` | `USER_INTERACTIVE` | `87.1` | Ambiguous (non-monotonic: tier migration) | base=1.43ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.43 | 2.07 | 2.84 | 2.86 | 2.00 | 4.49 | 7.51 | 79.48 | 79.41 | 87.26 | 87.63 | 87.32 |

## 3. 단일 스레드 QoS 정규화 비교

| Kernel | Unit | USER_INTERACTIVE | USER_INITIATED | DEFAULT | UTILITY | BACKGROUND |
| --- | --- | --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.680 (IQR 0.003, 1.00x) | 0.653 (IQR 0.018, 0.96x) | 0.651 (IQR 0.003, 0.96x) | 0.650 (IQR 0.001, 0.96x) | 0.651 (IQR 0.003, 0.96x) |
| `dep_int_shiftxor` | `ns_per_op` | 0.656 (IQR 0.004, 1.00x) | 0.655 (IQR 0.011, 1.00x) | 0.628 (IQR 0.002, 0.96x) | 0.629 (IQR 0.002, 0.96x) | 0.631 (IQR 0.004, 0.96x) |
| `indep_fp32_fma` | `gflops` | 109.689 (IQR 0.732, 1.00x) | 109.558 (IQR 0.622, 1.00x) | 109.593 (IQR 0.482, 1.00x) | 108.238 (IQR 1.721, 0.99x) | 109.599 (IQR 0.813, 1.00x) |
| `indep_int64_alu` | `gsteps_per_s` | 9.122 (IQR 0.037, 1.00x) | 9.104 (IQR 0.070, 1.00x) | 9.131 (IQR 0.086, 1.00x) | 9.111 (IQR 0.032, 1.00x) | 9.119 (IQR 0.054, 1.00x) |

## 4. 간섭 원인 분해 (`interference_breakdown`, Exp 1G — 전경 `USER_INTERACTIVE` 1T)

| Working Set | bg_none | bg_p4_compute | bg_p4_stream | bg_e6_stream |
| --- | --- | --- | --- | --- |
| `32KB` | 1.27 ns | 1.34 ns (+5.8%) | 1.34 ns (+5.8%) | 1.25 ns (-1.1%) |
| `64KB` | 1.26 ns | 1.39 ns (+10.7%) | 1.38 ns (+9.7%) | 1.26 ns (-0.1%) |
| `80KB` | 1.26 ns | 4.92 ns (+291.9%) | 1.36 ns (+8.3%) | 1.26 ns (-0.1%) |
| `112KB` | 1.26 ns | 5.71 ns (+353.9%) | 1.36 ns (+8.1%) | 1.26 ns (-0.1%) |
| `256KB` | 2.83 ns | 6.52 ns (+129.9%) | 3.50 ns (+23.5%) | 2.82 ns (-0.6%) |
| `4MB` | 6.73 ns | 7.20 ns (+7.0%) | 9.10 ns (+35.3%) | 6.78 ns (+0.9%) |
| `16MB` | 7.45 ns | 9.96 ns (+33.6%) | 165.79 ns (+2124.1%) | 7.98 ns (+7.1%) |
| `32MB` | 33.40 ns | 38.26 ns (+14.5%) | 165.25 ns (+394.7%) | 49.88 ns (+49.3%) |

## 5. CPU ↔ Metal GPU 통일 메모리 동시 경합 (`coexec`, Exp 2A–2C)

### 5.1 동시 Triad 대역폭 (`dual_stream_bw`)
| CPU Workload | CPU QoS | CPU Threads | GPU Workload | CPU BW (GB/s) | GPU BW (GB/s) | Combined BW (GB/s) |
| --- | --- | --- | --- | --- | --- | --- |
| `none` | `N/A` | `0` | `gpu_stream_triad` | N/A | 148.32 (IQR 1.50) | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `none` | 130.39 (IQR 1.61) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `gpu_stream_triad` | 59.71 (IQR 0.61) | 90.49 (IQR 0.70) | 150.24 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `none` | 138.50 (IQR 0.98) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `gpu_stream_triad` | 56.93 (IQR 2.17) | 93.10 (IQR 2.26) | 150.05 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `none` | 129.44 (IQR 0.89) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `gpu_stream_triad` | 56.41 (IQR 0.66) | 93.41 (IQR 1.44) | 149.65 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `none` | 134.04 (IQR 0.88) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `gpu_stream_triad` | 67.88 (IQR 1.78) | 75.57 (IQR 2.17) | 143.66 |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `none` | 27.67 (IQR 1.90) | N/A | N/A |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `gpu_stream_triad` | 20.94 (IQR 0.46) | 120.38 (IQR 1.61) | 141.27 |

### 5.2 GPU 배경 부하 vs 전경 CPU (`gpu_bg_vs_cpu_fg`)
| CPU Victim | Unit | none | gpu_stream_triad | mps_sgemm_fp32 |
| --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.68 | 0.67 (-0.7%) | 0.68 (-0.0%) |
| `indep_fp32_fma` | `gflops` | 102.86 | 109.79 (+6.7%) | 109.94 (+6.9%) |
| `chase_4mb` | `ns_per_hop` | 6.88 | 6.91 (+0.4%) | 7.09 (+3.0%) |
| `chase_16mb` | `ns_per_hop` | 25.94 | 102.11 (+293.7%) | 52.58 (+102.7%) |
| `chase_32mb` | `ns_per_hop` | 32.26 | 91.41 (+183.3%) | 51.56 (+59.8%) |

### 5.3 CPU 메모리 스트리밍 vs GPU `MPSMatrixMultiplication` (`cpu_bg_vs_gpu_gemm`)
| GEMM N | none | cpu_stream_ui_2t | cpu_stream_ui_6t | cpu_stream_bg_6t |
| --- | --- | --- | --- | --- |
| `2048` | 4874.6 GF/s | 3546.0 GF/s (-27.3%) | 3544.2 GF/s (-27.3%) | 4812.9 GF/s (-1.3%) |
| `4096` | 4862.4 GF/s | 2678.1 GF/s (-44.9%) | 2723.8 GF/s (-44.0%) | 4732.1 GF/s (-2.7%) |

## 6. 통일 메모리 Roofline & Accelerate/GPU 피크 (Exp 3A–3B)

- Roofline 플롯: `roofline_v4_r3.png`
- CPU STREAM 최대: `144.45 GB/s` / Metal GPU STREAM 최대: `150.38 GB/s`
- CPU NEON FP32 피크 (동적 분배, 24-스트림): `998.53 GFLOP/s` / 고정 작업량 (12-스트림, 가장 느린 코어에 묶인 하한): `598.88 GFLOP/s`
- CPU Accelerate MT SGEMM 최대: `2234.26 GFLOP/s` / Parallel SGEMM 최대: `2223.82 GFLOP/s`
- Metal GPU `gpu_fp32_fma_peak`: `4340.92 GFLOP/s` / `gpu_fp16_fma_peak`: `8282.82 GFLOP/s`
- Metal GPU `mps_sgemm` (FP32) 최대: `4870.38 GFLOP/s` / `mps_hgemm` (FP16) 최대: `20487.79 GFLOP/s`

### 6.1 Accelerate (`cblas_sgemm`) 스레딩·계층·병렬 스케일링
| Kernel | Profile/QoS | Threads | N | Time Med (ms) | GFLOP/s Med | GFLOP/s IQR | eff_cpu_threads |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `0.154` | `1743.1` | `1.2` | `1.00` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `0.982` | `2186.8` | `8.0` | `1.96` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `7.689` | `2234.3` | `9.4` | `1.97` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `63.723` | `2156.8` | `6.1` | `1.99` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `1.110` | `1935.2` | `19.2` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `8.681` | `1979.0` | `17.5` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `1.111` | `1932.1` | `4.9` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `9.235` | `1860.3` | `19.4` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `1.111` | `1932.1` | `8.5` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `9.221` | `1863.2` | `8.1` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `1.111` | `1933.0` | `14.9` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `9.273` | `1852.6` | `94.7` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `4.417` | `1944.5` | `12.4` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `8.620` | `1992.9` | `49.8` | `1.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `23.964` | `1075.4` | `78.2` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `44.771` | `767.5` | `49.4` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `81.133` | `635.3` | `31.1` | `5.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `70.156` | `979.5` | `78.1` | `7.49` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `103.509` | `995.9` | `29.5` | `10.90` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `512` | `4.915` | `1747.8` | `4.9` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `512` | `8.630` | `1990.8` | `24.8` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `512` | `13.368` | `1927.7` | `2.5` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `512` | `17.626` | `1949.4` | `9.8` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `512` | `26.693` | `1930.9` | `5.5` | `5.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `512` | `30.902` | `2223.8` | `19.8` | `7.44` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `512` | `47.563` | `2167.2` | `47.1` | `10.22` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `256` | `4.831` | `1736.6` | `14.7` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `256` | `8.873` | `1890.9` | `28.9` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `256` | `13.679` | `1839.7` | `5.1` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `256` | `18.012` | `1862.9` | `8.2` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `256` | `27.216` | `1849.4` | `5.2` | `5.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `256` | `31.043` | `2161.8` | `4.7` | `7.44` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `256` | `47.113` | `2136.6` | `18.8` | `10.06` |

### 6.2 전체 Roofline 테이블
| Backend | Kernel | Timer/QoS | Threads | Problem Size | AI (FLOP/B) | Time Med (ms) | BW Med (GB/s) | GFLOP/s Med | freq_mhz | power_mw |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `1` | `134217728` | `0.000000` | `2.289000` | `117.271934` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `2` | `134217728` | `0.000000` | `1.877958` | `142.940074` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `6` | `134217728` | `0.000000` | `1.952916` | `137.453662` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `12` | `134217728` | `0.000000` | `1.989458` | `134.928938` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `1` | `134217728` | `0.125000` | `2.268083` | `118.353454` | `14.794182` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `2` | `134217728` | `0.125000` | `1.858291` | `144.452863` | `18.056608` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `6` | `134217728` | `0.125000` | `1.935666` | `138.678603` | `17.334825` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `12` | `134217728` | `0.125000` | `1.971750` | `136.140716` | `17.017589` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `1` | `134217728` | `0.083333` | `3.061166` | `131.535887` | `10.961324` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `2` | `134217728` | `0.083333` | `2.893083` | `139.177889` | `11.598157` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `6` | `134217728` | `0.083333` | `3.074708` | `130.956560` | `10.913047` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `12` | `134217728` | `0.083333` | `3.042750` | `132.331997` | `11.027666` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `1` | `134217728` | `0.166667` | `3.069292` | `131.187643` | `21.864607` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `2` | `134217728` | `0.166667` | `2.892292` | `139.215952` | `23.202659` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `6` | `134217728` | `0.166667` | `3.083000` | `130.604341` | `21.767390` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `12` | `134217728` | `0.166667` | `3.002000` | `134.128309` | `22.354718` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `1` | `20000000` | `15000000.000000` | `17.523083` | `0.000007` | `109.569760` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `2` | `20000000` | `15000000.000000` | `17.828042` | `0.000014` | `215.391012` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `6` | `20000000` | `15000000.000000` | `24.925375` | `0.000031` | `462.179606` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `12` | `20000000` | `15000000.000000` | `38.471958` | `0.000040` | `598.877759` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `1` | `500` | `15000000.000000` | `15.161250` | `0.000008` | `126.638635` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `2` | `1000` | `15000000.000000` | `15.324625` | `0.000017` | `250.577094` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `6` | `3000` | `15000000.000000` | `19.544292` | `0.000039` | `589.430408` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `12` | `6000` | `15000000.000000` | `23.073959` | `0.000067` | `998.528254` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `256` | `42.666667` | `0.019458` | `40.416898` | `1724.454312` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `512` | `85.333333` | `0.154208` | `20.399253` | `1740.736252` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `1024` | `170.666667` | `1.007792` | `12.485624` | `2130.879832` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `2048` | `341.333333` | `7.696750` | `6.539338` | `2232.093960` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `4096` | `682.666667` | `63.878833` | `3.151695` | `2151.557050` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `85.333333` | `0.154000` | `20.426805` | `1743.087377` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `170.666667` | `0.982000` | `12.813556` | `2186.846892` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `341.333333` | `7.689292` | `6.545680` | `2234.258913` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `682.666667` | `63.722833` | `3.159411` | `2156.824281` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `170.666667` | `1.109708` | `11.338940` | `1935.179027` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `341.333333` | `8.681250` | `5.797742` | `1978.962613` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `170.666667` | `1.111458` | `11.321086` | `1932.132072` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `341.333333` | `9.235167` | `5.449999` | `1860.266218` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `170.666667` | `1.111500` | `11.320659` | `1932.059063` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `341.333333` | `9.220542` | `5.458643` | `1863.216846` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `170.666667` | `1.110958` | `11.326182` | `1933.001651` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `341.333333` | `9.273417` | `5.427519` | `1852.593190` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `170.666667` | `4.417458` | `11.393803` | `1944.542448` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `170.666667` | `8.620375` | `11.677369` | `1992.937568` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `170.666667` | `23.963958` | `6.300918` | `1075.356741` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `170.666667` | `44.771208` | `4.496787` | `767.451670` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `170.666667` | `81.132584` | `3.722178` | `635.251646` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `170.666667` | `70.156250` | `5.739377` | `979.520381` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `170.666667` | `103.508667` | `5.835065` | `995.851054` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `512` | `85.333333` | `4.914625` | `20.482396` | `1747.831135` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `512` | `85.333333` | `8.629833` | `23.329141` | `1990.753377` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `512` | `85.333333` | `13.368125` | `22.590295` | `1927.705178` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `512` | `85.333333` | `17.626042` | `22.844220` | `1949.373454` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `512` | `85.333333` | `26.692667` | `22.627180` | `1930.852678` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `512` | `85.333333` | `30.901584` | `26.060359` | `2223.817288` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `512` | `85.333333` | `47.563250` | `25.396909` | `2167.202937` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `256` | `42.666667` | `4.830542` | `40.701023` | `1736.576972` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `256` | `42.666667` | `8.872750` | `44.317264` | `1890.869911` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `256` | `42.666667` | `13.679208` | `43.118286` | `1839.713527` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `256` | `42.666667` | `18.011500` | `43.662771` | `1862.944896` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `256` | `42.666667` | `27.215709` | `43.344379` | `1849.360162` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `256` | `42.666667` | `31.043375` | `50.666656` | `2161.777320` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `256` | `42.666667` | `47.113166` | `50.077212` | `2136.627710` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_copy` | `GPU_TS` | `1` | `134217728` | `0.000000` | `1.785000` | `150.384009` | `0.000000` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_triad` | `GPU_TS` | `1` | `134217728` | `0.166667` | `2.772083` | `145.252915` | `24.208819` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `512` | `85.333333` | `0.061750` | `50.942960` | `4347.132572` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `1024` | `170.666667` | `0.446917` | `28.154940` | `4805.109703` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `2048` | `341.333333` | `3.527417` | `14.268699` | `4870.382712` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `4096` | `682.666667` | `28.294125` | `7.115491` | `4857.508527` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp32_fma_peak` | `GPU_TS` | `1` | `4096` | `4194304.000000` | `15.830625` | `0.001035` | `4340.920001` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp16_fma_peak` | `GPU_TS` | `1` | `4096` | `8388608.000000` | `8.296625` | `0.000987` | `8282.823039` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `512` | `170.666667` | `0.017292` | `90.960831` | `15523.981905` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `1024` | `341.333333` | `0.113583` | `55.390663` | `18906.679783` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `2048` | `682.666667` | `0.838542` | `30.011417` | `20487.794148` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `4096` | `1365.333333` | `7.320375` | `13.751112` | `18774.851509` | `N/A` | `N/A` |

## 7. 미검증 / 한계 항목

- 실제 클러스터 거주율, 클럭 주파수(MHz), 소비 전력(mW)은 `sudo powermetrics` 미실행으로 **미측정(`N/A`)**이다.
- STREAM 대역폭은 명목 트래픽 기준이며 Write-Allocate 및 SLC 적중률 보정이 포함되지 않았다.
- 장시간 열 스로틀링 곡선 및 다중 프로세스 재시작 간 분산(CV)은 별도 반복 실험 전까지 미검증이다.
