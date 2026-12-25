# `m6-arch-bench` 분석 요약 (`v4_r2`)

> **증거 구분 원칙**: 본 보고서는 실측 수치(CSV/JSON)와 캐시·처리량 지문 기반 **추론**을 분리한다. `sudo powermetrics` 미실행 시 주파수/전력/클러스터 거주율은 `N/A`로 유지한다.

## 1. 실행 환경 및 위생 메타데이터

- **SoC / OS**: `Apple M6` / macOS `27.3.1`
- **Topology**: `hw.ncpu=12`, `hw.nperflevels=3`, `cacheline=128B`, `tbfreq=24000000Hz` (`numer/denom=125/3`)
- **Run ID / Mode / Timestamp**: `cpu_tiers_full_20261225T133708Z` / `full` / `2026-12-25T13:37:08Z`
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

- 캐시 계층 곡선 플롯: `cache_tiers_v4_r2.png`

### 2.1 연산 지연시간/처리량
| Profile | Probe QoS | dep_fp32 (ns) | dep_int (ns) | indep_fp32 (GF/s) | indep_int64 (Gs/s) |
| --- | --- | --- | --- | --- | --- |
| `occ0_ui` | `USER_INTERACTIVE` | 0.651 (IQR 0.002) | 0.630 (IQR 0.002) | 109.592 (IQR 0.653) | 9.096 (IQR 0.056) |
| `occ2ui_init` | `USER_INITIATED` | 0.741 (IQR 0.056) | 0.666 (IQR 0.006) | 102.021 (IQR 19.712) | 8.926 (IQR 0.353) |
| `occ2ui_def` | `DEFAULT` | 0.739 (IQR 0.079) | 0.667 (IQR 0.002) | 106.175 (IQR 17.159) | 8.987 (IQR 0.157) |
| `occ2ui_bg` | `BACKGROUND` | 0.702 (IQR 0.052) | 0.666 (IQR 0.002) | 100.167 (IQR 12.874) | 8.510 (IQR 0.585) |
| `occ6ui_util` | `UTILITY` | 0.812 (IQR 0.119) | 0.672 (IQR 0.003) | 82.799 (IQR 16.384) | 8.044 (IQR 1.651) |

### 2.2 캐시 경계 지문 (`ns_per_hop`)
| Profile | Inferred Tier (Heuristic) | Evidence | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB | 32MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `occ0_ui` | Super candidate (L1D<=128KB) | base=1.26ns, L1_jump=160KB, L2_jump=20MB | 1.26 | 1.26 | 1.26 | 1.26 | 1.26 | 1.31 | 2.42 | 6.62 | 7.02 | 7.35 | 7.24 | 11.95 | 19.75 | 33.54 |
| `occ2ui_init` | Super candidate (L1D<=128KB) | base=1.34ns, L1_jump=160KB, L2_jump=16MB | 1.33 | 1.34 | 1.34 | 1.33 | 1.35 | 1.39 | 3.07 | 7.20 | 7.52 | 7.72 | 14.63 | 15.96 | 22.42 | 38.62 |
| `occ2ui_def` | Efficiency candidate (L1D<=96KB) | base=1.34ns, L1_jump=112KB, L2_jump=20MB | 1.33 | 1.34 | 1.34 | 1.34 | 2.13 | 2.68 | 2.56 | 7.13 | 7.65 | 7.59 | 8.56 | 16.19 | 22.61 | 37.75 |
| `occ2ui_bg` | Super candidate (L1D<=128KB) | base=1.34ns, L1_jump=160KB, L2_jump=20MB | 1.33 | 1.34 | 1.34 | 1.33 | 1.35 | 1.39 | 3.58 | 7.13 | 7.57 | 7.80 | 8.40 | 16.76 | 22.07 | 37.73 |
| `occ6ui_util` | Ambiguous (non-monotonic: tier migration) | base=1.40ns, L1_jump=80KB, L2_jump=20MB | 1.34 | 1.40 | 2.73 | 2.21 | 2.03 | 1.40 | 5.40 | 7.14 | 7.85 | 7.86 | 8.61 | 15.56 | 20.51 | 39.25 |

### 2.3 동시 6-스레드 무할당 계층 지문 (`parallel_tier_fingerprint`, Exp 1H)

| Thread Label | QoS | indep_fp32 (GF/s) | Inferred Tier | L1/L2 Step | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `par6_bg_t0` | `BACKGROUND` | `109.9` | Super candidate (L1D<=128KB) | base=1.25ns, L1_jump=160KB, L2_jump=20MB | 1.25 | 1.25 | 1.25 | 1.25 | 1.25 | 1.32 | 2.40 | 6.73 | 6.99 | 7.17 | 7.38 | 12.41 | 20.73 |
| `par6_bg_t1` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.17ns, L1_jump=112KB, L2_jump=12MB | 5.15 | 3.74 | 5.11 | 5.43 | 15.29 | 16.63 | 18.95 | 83.56 | 139.82 | 156.51 | 139.90 | 136.01 | 137.77 |
| `par6_bg_t2` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.16ns, L1_jump=112KB, L2_jump=12MB | 5.15 | 3.70 | 5.13 | 5.26 | 14.72 | 16.41 | 18.18 | 91.34 | 142.63 | 153.39 | 139.63 | 135.64 | 139.78 |
| `par6_bg_t3` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.17ns, L1_jump=112KB, L2_jump=12MB | 5.15 | 3.79 | 5.11 | 5.45 | 14.34 | 16.44 | 18.95 | 81.59 | 141.55 | 160.21 | 141.88 | 135.62 | 138.97 |
| `par6_bg_t4` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.18ns, L1_jump=112KB, L2_jump=12MB | 5.15 | 3.81 | 5.13 | 5.47 | 14.57 | 17.77 | 19.37 | 28.10 | 143.69 | 158.86 | 140.39 | 139.54 | 139.27 |
| `par6_bg_t5` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.19ns, L1_jump=112KB, L2_jump=12MB | 5.15 | 3.70 | 5.11 | 5.42 | 15.79 | 16.68 | 18.40 | 89.47 | 137.70 | 154.56 | 142.51 | 135.34 | 137.91 |
| `par6_ui_t0` | `USER_INTERACTIVE` | `88.5` | Performance candidate (L1D<=64KB) | base=1.42ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.42 | 2.31 | 3.62 | 4.59 | 2.51 | 4.12 | 7.69 | 80.84 | 80.01 | 87.49 | 87.22 | 87.27 |
| `par6_ui_t1` | `USER_INTERACTIVE` | `81.3` | Ambiguous (non-monotonic: tier migration) | base=1.35ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.35 | 2.23 | 1.58 | 1.54 | 2.10 | 3.86 | 7.94 | 77.02 | 79.99 | 87.58 | 87.23 | 87.51 |
| `par6_ui_t2` | `USER_INTERACTIVE` | `107.2` | Ambiguous (non-monotonic: tier migration) | base=1.35ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.35 | 3.11 | 1.36 | 1.34 | 3.83 | 4.26 | 7.83 | 81.63 | 80.62 | 87.65 | 87.12 | 87.15 |
| `par6_ui_t3` | `USER_INTERACTIVE` | `81.7` | Ambiguous (non-monotonic: tier migration) | base=1.35ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.35 | 3.21 | 1.34 | 3.29 | 1.37 | 4.80 | 7.67 | 81.97 | 80.42 | 87.68 | 87.28 | 87.53 |
| `par6_ui_t4` | `USER_INTERACTIVE` | `85.6` | Ambiguous (non-monotonic: tier migration) | base=1.35ns, L1_jump=112KB, L2_jump=12MB | 1.34 | 1.35 | 1.37 | 1.77 | 2.33 | 1.37 | 4.32 | 7.63 | 81.30 | 80.39 | 87.83 | 87.40 | 87.20 |
| `par6_ui_t5` | `USER_INTERACTIVE` | `81.3` | Performance candidate (L1D<=64KB) | base=1.43ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.43 | 3.17 | 4.52 | 3.13 | 3.90 | 3.77 | 7.90 | 82.36 | 80.31 | 87.92 | 87.27 | 87.41 |

## 3. 단일 스레드 QoS 정규화 비교

| Kernel | Unit | USER_INTERACTIVE | USER_INITIATED | DEFAULT | UTILITY | BACKGROUND |
| --- | --- | --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.650 (IQR 0.004, 1.00x) | 0.652 (IQR 0.005, 1.00x) | 0.651 (IQR 0.001, 1.00x) | 0.650 (IQR 0.003, 1.00x) | 0.650 (IQR 0.005, 1.00x) |
| `dep_int_shiftxor` | `ns_per_op` | 0.630 (IQR 0.005, 1.00x) | 0.629 (IQR 0.002, 1.00x) | 0.629 (IQR 0.002, 1.00x) | 0.630 (IQR 0.003, 1.00x) | 0.629 (IQR 0.002, 1.00x) |
| `indep_fp32_fma` | `gflops` | 109.638 (IQR 0.428, 1.00x) | 109.592 (IQR 0.762, 1.00x) | 109.358 (IQR 1.371, 1.00x) | 109.501 (IQR 0.667, 1.00x) | 109.359 (IQR 1.122, 1.00x) |
| `indep_int64_alu` | `gsteps_per_s` | 9.112 (IQR 0.052, 1.00x) | 9.115 (IQR 0.039, 1.00x) | 9.115 (IQR 0.059, 1.00x) | 9.125 (IQR 0.047, 1.00x) | 8.967 (IQR 0.182, 0.98x) |

## 4. 간섭 원인 분해 (`interference_breakdown`, Exp 1G — 전경 `USER_INTERACTIVE` 1T)

| Working Set | bg_none | bg_p4_compute | bg_p4_stream | bg_e6_stream |
| --- | --- | --- | --- | --- |
| `32KB` | 1.26 ns | 1.34 ns (+6.9%) | 1.34 ns (+6.9%) | 1.25 ns (-0.1%) |
| `64KB` | 1.26 ns | 1.40 ns (+11.1%) | 1.40 ns (+11.7%) | 1.26 ns (-0.1%) |
| `80KB` | 1.26 ns | 4.98 ns (+295.4%) | 5.56 ns (+341.3%) | 1.26 ns (-0.3%) |
| `112KB` | 1.26 ns | 3.76 ns (+198.5%) | 5.36 ns (+325.4%) | 1.26 ns (-0.3%) |
| `256KB` | 2.83 ns | 6.42 ns (+126.5%) | 5.35 ns (+88.8%) | 2.82 ns (-0.6%) |
| `4MB` | 6.64 ns | 7.22 ns (+8.6%) | 8.69 ns (+30.9%) | 6.78 ns (+2.1%) |
| `16MB` | 7.45 ns | 11.16 ns (+49.8%) | 165.75 ns (+2126.0%) | 7.63 ns (+2.5%) |
| `32MB` | 33.68 ns | 37.95 ns (+12.7%) | 165.67 ns (+391.9%) | 39.06 ns (+16.0%) |

## 5. CPU ↔ Metal GPU 통일 메모리 동시 경합 (`coexec`, Exp 2A–2C)

### 5.1 동시 Triad 대역폭 (`dual_stream_bw`)
| CPU Workload | CPU QoS | CPU Threads | GPU Workload | CPU BW (GB/s) | GPU BW (GB/s) | Combined BW (GB/s) |
| --- | --- | --- | --- | --- | --- | --- |
| `none` | `N/A` | `0` | `gpu_stream_triad` | N/A | 148.15 (IQR 0.57) | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `none` | 130.31 (IQR 1.96) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `gpu_stream_triad` | 59.72 (IQR 0.32) | 90.27 (IQR 1.04) | 150.16 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `none` | 138.72 (IQR 1.26) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `gpu_stream_triad` | 57.36 (IQR 0.53) | 93.38 (IQR 0.69) | 151.11 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `none` | 130.03 (IQR 0.31) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `gpu_stream_triad` | 56.61 (IQR 0.64) | 92.87 (IQR 0.83) | 149.43 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `none` | 133.17 (IQR 1.18) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `gpu_stream_triad` | 67.28 (IQR 0.64) | 76.71 (IQR 0.86) | 143.55 |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `none` | 28.44 (IQR 1.99) | N/A | N/A |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `gpu_stream_triad` | 20.49 (IQR 0.46) | 121.71 (IQR 1.81) | 142.42 |

### 5.2 GPU 배경 부하 vs 전경 CPU (`gpu_bg_vs_cpu_fg`)
| CPU Victim | Unit | none | gpu_stream_triad | mps_sgemm_fp32 |
| --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.65 | 0.65 (+0.2%) | 0.65 (+0.2%) |
| `indep_fp32_fma` | `gflops` | 109.92 | 109.79 (-0.1%) | 109.96 (+0.0%) |
| `chase_4mb` | `ns_per_hop` | 6.70 | 6.73 (+0.4%) | 6.70 (-0.1%) |
| `chase_16mb` | `ns_per_hop` | 20.68 | 79.94 (+286.6%) | 39.53 (+91.2%) |
| `chase_32mb` | `ns_per_hop` | 27.84 | 99.51 (+257.4%) | 50.12 (+80.0%) |

### 5.3 CPU 메모리 스트리밍 vs GPU `MPSMatrixMultiplication` (`cpu_bg_vs_gpu_gemm`)
| GEMM N | none | cpu_stream_ui_2t | cpu_stream_ui_6t | cpu_stream_bg_6t |
| --- | --- | --- | --- | --- |
| `2048` | 4875.7 GF/s | 3539.6 GF/s (-27.4%) | 3581.6 GF/s (-26.5%) | 4814.1 GF/s (-1.3%) |
| `4096` | 4759.4 GF/s | 2754.9 GF/s (-42.1%) | 2750.1 GF/s (-42.2%) | 4572.0 GF/s (-3.9%) |

## 6. 통일 메모리 Roofline & Accelerate/GPU 피크 (Exp 3A–3B)

- Roofline 플롯: `roofline_v4_r2.png`
- CPU STREAM 최대: `143.36 GB/s` / Metal GPU STREAM 최대: `150.16 GB/s`
- CPU NEON FP32 피크 (동적 분배, 24-스트림): `1000.21 GFLOP/s` / 고정 작업량 (12-스트림, 가장 느린 코어에 묶인 하한): `617.82 GFLOP/s`
- CPU Accelerate MT SGEMM 최대: `2236.83 GFLOP/s` / Parallel SGEMM 최대: `2179.91 GFLOP/s`
- Metal GPU `gpu_fp32_fma_peak`: `4340.26 GFLOP/s` / `gpu_fp16_fma_peak`: `8280.04 GFLOP/s`
- Metal GPU `mps_sgemm` (FP32) 최대: `4870.79 GFLOP/s` / `mps_hgemm` (FP16) 최대: `20508.18 GFLOP/s`

### 6.1 Accelerate (`cblas_sgemm`) 스레딩·계층·병렬 스케일링
| Kernel | Profile/QoS | Threads | N | Time Med (ms) | GFLOP/s Med | GFLOP/s IQR | eff_cpu_threads |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `0.154` | `1746.4` | `6.2` | `1.00` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `0.983` | `2185.3` | `9.7` | `1.96` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `7.680` | `2236.8` | `10.2` | `1.98` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `63.574` | `2161.9` | `14.2` | `1.99` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `1.096` | `1958.9` | `3.9` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `8.668` | `1982.0` | `12.5` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `1.113` | `1930.0` | `5.6` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `9.229` | `1861.6` | `16.5` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `1.115` | `1926.5` | `10.7` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `9.265` | `1854.3` | `15.7` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `1.106` | `1941.5` | `2.1` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `9.280` | `1851.2` | `32.0` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `4.418` | `1944.5` | `8.3` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `8.444` | `2034.6` | `37.3` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `19.444` | `1325.4` | `80.7` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `35.505` | `967.8` | `72.8` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `72.619` | `709.7` | `52.4` | `5.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `65.293` | `1052.5` | `60.4` | `7.60` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `94.844` | `1086.8` | `80.9` | `10.93` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `512` | `4.916` | `1747.4` | `10.5` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `512` | `8.781` | `1956.5` | `92.1` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `512` | `13.333` | `1932.8` | `5.6` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `512` | `17.443` | `1969.8` | `3.9` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `512` | `27.568` | `1869.5` | `61.0` | `5.98` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `512` | `31.583` | `2175.8` | `52.7` | `7.51` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `512` | `48.958` | `2105.5` | `54.8` | `10.03` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `256` | `4.835` | `1734.9` | `14.4` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `256` | `8.827` | `1900.7` | `22.4` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `256` | `13.736` | `1832.0` | `1.3` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `256` | `17.833` | `1881.6` | `1.8` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `256` | `26.955` | `1867.2` | `4.0` | `5.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `256` | `30.785` | `2179.9` | `4.6` | `7.43` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `256` | `47.031` | `2140.4` | `28.4` | `10.30` |

### 6.2 전체 Roofline 테이블
| Backend | Kernel | Timer/QoS | Threads | Problem Size | AI (FLOP/B) | Time Med (ms) | BW Med (GB/s) | GFLOP/s Med | freq_mhz | power_mw |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `1` | `134217728` | `0.000000` | `2.328583` | `115.278457` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `2` | `134217728` | `0.000000` | `1.906125` | `140.827834` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `6` | `134217728` | `0.000000` | `1.948625` | `137.756344` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `12` | `134217728` | `0.000000` | `1.982208` | `135.422446` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `1` | `134217728` | `0.125000` | `2.264792` | `118.525435` | `14.815679` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `2` | `134217728` | `0.125000` | `1.872416` | `143.363150` | `17.920394` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `6` | `134217728` | `0.125000` | `1.935416` | `138.696516` | `17.337064` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `12` | `134217728` | `0.125000` | `1.974167` | `135.974037` | `16.996755` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `1` | `134217728` | `0.083333` | `3.069000` | `131.200125` | `10.933344` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `2` | `134217728` | `0.083333` | `2.909334` | `138.400467` | `11.533372` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `6` | `134217728` | `0.083333` | `3.081042` | `130.687340` | `10.890612` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `12` | `134217728` | `0.083333` | `3.079584` | `130.749213` | `10.895768` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `1` | `134217728` | `0.166667` | `3.075750` | `130.912195` | `21.818699` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `2` | `134217728` | `0.166667` | `2.906292` | `138.545330` | `23.090888` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `6` | `134217728` | `0.166667` | `3.081750` | `130.657316` | `21.776219` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `12` | `134217728` | `0.166667` | `3.017875` | `133.422751` | `22.237125` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `1` | `20000000` | `15000000.000000` | `17.529250` | `0.000007` | `109.531212` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `2` | `20000000` | `15000000.000000` | `17.704791` | `0.000014` | `216.890445` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `6` | `20000000` | `15000000.000000` | `24.848167` | `0.000031` | `463.615686` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `12` | `20000000` | `15000000.000000` | `37.292375` | `0.000041` | `617.820667` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `1` | `500` | `15000000.000000` | `15.165833` | `0.000008` | `126.600365` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `2` | `1000` | `15000000.000000` | `15.332000` | `0.000017` | `250.456561` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `6` | `3000` | `15000000.000000` | `19.560000` | `0.000039` | `588.957055` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `12` | `6000` | `15000000.000000` | `23.035208` | `0.000067` | `1000.208029` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `256` | `42.666667` | `0.019458` | `40.416898` | `1724.454312` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `512` | `85.333333` | `0.154000` | `20.426805` | `1743.087377` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `1024` | `170.666667` | `1.002750` | `12.548404` | `2141.594264` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `2048` | `341.333333` | `7.690000` | `6.545078` | `2234.053210` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `4096` | `682.666667` | `63.674166` | `3.161825` | `2158.472770` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `85.333333` | `0.153709` | `20.465477` | `1746.387368` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `170.666667` | `0.982708` | `12.804324` | `2185.271360` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `341.333333` | `7.680459` | `6.553208` | `2236.828448` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `682.666667` | `63.574084` | `3.166803` | `2161.870763` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `170.666667` | `1.096250` | `11.478141` | `1958.936053` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `341.333333` | `8.668000` | `5.806605` | `1981.987677` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `170.666667` | `1.112708` | `11.308368` | `1929.961542` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `341.333333` | `9.228625` | `5.453862` | `1861.584926` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `170.666667` | `1.114709` | `11.288069` | `1926.497093` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `341.333333` | `9.264959` | `5.432474` | `1854.284426` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `170.666667` | `1.106083` | `11.376101` | `1941.521249` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `341.333333` | `9.280291` | `5.423499` | `1851.220957` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `170.666667` | `4.417500` | `11.393695` | `1944.523960` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `170.666667` | `8.443958` | `11.921340` | `2034.575395` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `170.666667` | `19.443625` | `7.765782` | `1325.360049` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `170.666667` | `35.504500` | `5.670453` | `967.757281` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `170.666667` | `72.619292` | `4.158535` | `709.723355` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `170.666667` | `65.292959` | `6.166870` | `1052.479131` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `170.666667` | `94.844500` | `6.368105` | `1086.823328` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `512` | `85.333333` | `4.915791` | `20.477538` | `1747.416559` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `512` | `85.333333` | `8.780792` | `22.928068` | `1956.528430` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `512` | `85.333333` | `13.332833` | `22.650092` | `1932.807812` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `512` | `85.333333` | `17.442916` | `23.084052` | `1969.839124` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `512` | `85.333333` | `27.568375` | `21.908429` | `1869.519243` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `512` | `85.333333` | `31.583083` | `25.498029` | `2175.831813` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `512` | `85.333333` | `48.958250` | `24.673258` | `2105.451382` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `256` | `42.666667` | `4.835125` | `40.662444` | `1734.930948` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `256` | `42.666667` | `8.826708` | `44.548432` | `1900.733093` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `256` | `42.666667` | `13.736500` | `42.938449` | `1832.040476` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `256` | `42.666667` | `17.832958` | `44.099919` | `1881.596536` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `256` | `42.666667` | `26.955041` | `43.763539` | `1867.244350` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `256` | `42.666667` | `30.785084` | `51.091756` | `2179.914922` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `256` | `42.666667` | `47.031167` | `50.164522` | `2140.352928` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_copy` | `GPU_TS` | `1` | `134217728` | `0.000000` | `1.787625` | `150.163181` | `0.000000` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_triad` | `GPU_TS` | `1` | `134217728` | `0.166667` | `2.696125` | `149.345147` | `24.890858` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `512` | `85.333333` | `0.061750` | `50.942960` | `4347.132572` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `1024` | `170.666667` | `0.446542` | `28.178585` | `4809.145160` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `2048` | `341.333333` | `3.527125` | `14.269879` | `4870.785473` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `4096` | `682.666667` | `28.282750` | `7.118353` | `4859.462164` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp32_fma_peak` | `GPU_TS` | `1` | `4096` | `4194304.000000` | `15.833042` | `0.001035` | `4340.257428` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp16_fma_peak` | `GPU_TS` | `1` | `4096` | `8388608.000000` | `8.299417` | `0.000987` | `8280.036967` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `512` | `170.666667` | `0.017375` | `90.524540` | `15449.521461` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `1024` | `341.333333` | `0.114375` | `55.007267` | `18775.813678` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `2048` | `682.666667` | `0.837708` | `30.041272` | `20508.175217` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `4096` | `1365.333333` | `7.327208` | `13.738288` | `18757.342102` | `N/A` | `N/A` |

## 7. 미검증 / 한계 항목

- 실제 클러스터 거주율, 클럭 주파수(MHz), 소비 전력(mW)은 `sudo powermetrics` 미실행으로 **미측정(`N/A`)**이다.
- STREAM 대역폭은 명목 트래픽 기준이며 Write-Allocate 및 SLC 적중률 보정이 포함되지 않았다.
- 장시간 열 스로틀링 곡선 및 다중 프로세스 재시작 간 분산(CV)은 별도 반복 실험 전까지 미검증이다.
