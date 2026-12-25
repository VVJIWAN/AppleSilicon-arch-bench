# `m6-arch-bench` 분석 요약 (`pm_v3`)

> **증거 구분 원칙**: 본 보고서는 실측 수치(CSV/JSON)와 캐시·처리량 지문 기반 **추론**을 분리한다. `sudo powermetrics` 미실행 시 주파수/전력/클러스터 거주율은 `N/A`로 유지한다.

## 1. 실행 환경 및 위생 메타데이터

- **SoC / OS**: `Apple M6` / macOS `27.3.1`
- **Topology**: `hw.ncpu=12`, `hw.nperflevels=3`, `cacheline=128B`, `tbfreq=24000000Hz` (`numer/denom=125/3`)
- **Run ID / Mode / Timestamp**: `cpu_tiers_full_20261225T130028Z` / `full` / `2026-12-25T13:00:28Z`
- **Git**: `commit=ee503a0`, `dirty=True`
- **Power**: `ac_power=AC Power`, `low_power_mode=0`
- **Swap (`vm.swapusage`)**: start `0.38 / 1024.00 MB` → end `0.38 / 1024.00 MB`
- **PMU (`freq_mhz` / `power_mw`)**: `N/A` / `N/A`

| Perflevel | Name | Cores | L1I | L1D | L2 | cpusperl2 | sharesl2 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `0` | `Super` | `2` | 192KB | 128KB | 20MB | `2` | `2` |
| `1` | `Performance` | `4` | 128KB | 64KB | 20MB | `4` | `1` |
| `2` | `Efficiency` | `6` | 160KB | 96KB | 8MB | `6` | `N/A` |

## 2. 점유 기반 계층 지문 포착 (`occupancy_tier_probe`, Exp 1F)

- 캐시 계층 곡선 플롯: `cache_tiers_pm_v3.png`

### 2.1 연산 지연시간/처리량
| Profile | Probe QoS | dep_fp32 (ns) | dep_int (ns) | indep_fp32 (GF/s) | indep_int64 (Gs/s) |
| --- | --- | --- | --- | --- | --- |
| `occ0_ui` | `USER_INTERACTIVE` | 0.649 (IQR 0.001) | 0.628 (IQR 0.001) | 109.847 (IQR 0.117) | 9.162 (IQR 0.063) |
| `occ2ui_init` | `USER_INITIATED` | 0.730 (IQR 0.075) | 0.666 (IQR 0.001) | 105.545 (IQR 16.435) | 8.987 (IQR 0.701) |
| `occ2ui_def` | `DEFAULT` | 0.725 (IQR 0.082) | 0.666 (IQR 0.000) | 105.890 (IQR 13.630) | 8.970 (IQR 0.622) |
| `occ2ui_bg` | `BACKGROUND` | 0.701 (IQR 0.082) | 0.665 (IQR 0.001) | 103.909 (IQR 18.250) | 9.004 (IQR 0.525) |
| `occ6ui_util` | `UTILITY` | 0.809 (IQR 0.117) | 0.671 (IQR 0.001) | 107.357 (IQR 25.494) | 8.937 (IQR 0.271) |

### 2.2 캐시 경계 지문 (`ns_per_hop`)
| Profile | Inferred Tier (Heuristic) | Evidence | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB | 32MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `occ0_ui` | Super candidate (L1D<=128KB) | base=1.26ns, L1_jump=160KB, L2_jump=20MB | 1.25 | 1.26 | 1.25 | 1.25 | 1.25 | 1.30 | 2.41 | 6.57 | 6.99 | 7.13 | 7.21 | 13.81 | 20.87 | 36.51 |
| `occ2ui_init` | Super candidate (L1D<=128KB) | base=1.33ns, L1_jump=128KB, L2_jump=20MB | 1.33 | 1.33 | 1.33 | 1.33 | 1.33 | 2.00 | 3.42 | 7.11 | 7.42 | 7.74 | 7.84 | 10.92 | 18.72 | 35.30 |
| `occ2ui_def` | Super candidate (L1D<=128KB) | base=1.34ns, L1_jump=160KB, L2_jump=20MB | 1.33 | 1.34 | 1.33 | 1.33 | 1.33 | 1.39 | 3.01 | 7.08 | 7.50 | 7.70 | 7.90 | 12.26 | 19.64 | 34.60 |
| `occ2ui_bg` | Super candidate (L1D<=128KB) | base=1.34ns, L1_jump=160KB, L2_jump=20MB | 1.33 | 1.34 | 1.33 | 1.34 | 1.33 | 1.38 | 3.02 | 7.08 | 7.50 | 7.70 | 7.86 | 14.46 | 19.94 | 35.08 |
| `occ6ui_util` | Ambiguous (non-monotonic: tier migration) | base=1.40ns, L1_jump=80KB, L2_jump=20MB | 1.34 | 1.40 | 2.52 | 1.34 | 4.86 | 2.14 | 3.29 | 7.13 | 7.83 | 8.04 | 8.01 | 15.78 | 20.72 | 33.02 |

### 2.3 동시 6-스레드 무할당 계층 지문 (`parallel_tier_fingerprint`, Exp 1H)

| Thread Label | QoS | indep_fp32 (GF/s) | Inferred Tier | L1/L2 Step | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `par6_bg_t0` | `BACKGROUND` | `110.0` | Super candidate (L1D<=128KB) | base=1.25ns, L1_jump=160KB, L2_jump=24MB | 1.25 | 1.25 | 1.25 | 1.25 | 1.25 | 1.30 | 2.42 | 6.69 | 6.99 | 7.37 | 7.26 | 8.41 | 17.46 |
| `par6_bg_t1` | `BACKGROUND` | `10.7` | Efficiency candidate (L1D<=96KB) | base=5.15ns, L1_jump=112KB, L2_jump=16MB | 2.36 | 5.15 | 5.17 | 5.39 | 14.71 | 16.69 | 18.43 | 111.78 | 157.23 | 150.50 | 164.25 | 160.35 | 144.66 |
| `par6_bg_t2` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.16ns, L1_jump=112KB, L2_jump=12MB | 2.36 | 5.16 | 5.16 | 5.42 | 14.05 | 16.51 | 18.30 | 110.34 | 149.54 | 156.29 | 166.17 | 158.03 | 145.57 |
| `par6_bg_t3` | `BACKGROUND` | `10.7` | Efficiency candidate (L1D<=96KB) | base=5.15ns, L1_jump=112KB, L2_jump=12MB | 2.31 | 5.15 | 5.16 | 5.39 | 15.85 | 17.10 | 18.47 | 78.00 | 152.09 | 149.31 | 164.27 | 158.81 | 143.37 |
| `par6_bg_t4` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.16ns, L1_jump=112KB, L2_jump=16MB | 2.33 | 5.16 | 5.17 | 5.42 | 14.46 | 17.22 | 18.20 | 116.40 | 156.08 | 147.88 | 163.01 | 159.13 | 142.00 |
| `par6_bg_t5` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.17ns, L1_jump=112KB, L2_jump=16MB | 2.43 | 5.17 | 5.17 | 5.47 | 14.12 | 16.06 | 20.27 | 117.83 | 146.32 | 149.25 | 165.22 | 158.52 | 143.26 |
| `par6_ui_t0` | `USER_INTERACTIVE` | `96.4` | Ambiguous (non-monotonic: tier migration) | base=1.39ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.39 | 3.33 | 2.32 | 2.99 | 1.62 | 5.51 | 7.56 | 53.75 | 79.26 | 87.16 | 86.56 | 87.09 |
| `par6_ui_t1` | `USER_INTERACTIVE` | `84.1` | Ambiguous (non-monotonic: tier migration) | base=1.43ns, L1_jump=112KB, L2_jump=12MB | 1.34 | 1.43 | 1.42 | 1.34 | 2.63 | 1.75 | 4.33 | 7.54 | 65.68 | 79.56 | 87.16 | 86.96 | 87.00 |
| `par6_ui_t2` | `USER_INTERACTIVE` | `82.7` | Ambiguous (non-monotonic: tier migration) | base=1.42ns, L1_jump=96KB, L2_jump=12MB | 1.34 | 1.42 | 1.78 | 3.77 | 1.89 | 2.08 | 4.06 | 7.31 | 47.97 | 77.13 | 85.42 | 86.51 | 86.94 |
| `par6_ui_t3` | `USER_INTERACTIVE` | `93.2` | Ambiguous (non-monotonic: tier migration) | base=1.42ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.42 | 3.31 | 1.34 | 2.68 | 1.41 | 5.09 | 7.54 | 51.16 | 79.28 | 86.93 | 85.75 | 87.04 |
| `par6_ui_t4` | `USER_INTERACTIVE` | `81.3` | Ambiguous (non-monotonic: tier migration) | base=1.42ns, L1_jump=96KB, L2_jump=12MB | 1.34 | 1.42 | 1.86 | 4.33 | 1.69 | 3.77 | 3.47 | 7.52 | 7.73 | 79.08 | 86.02 | 86.95 | 87.05 |
| `par6_ui_t5` | `USER_INTERACTIVE` | `81.3` | Efficiency candidate (L1D<=96KB) | base=1.35ns, L1_jump=112KB, L2_jump=12MB | 1.34 | 1.35 | 1.36 | 1.44 | 3.16 | 2.23 | 3.48 | 7.63 | 59.88 | 78.59 | 86.36 | 86.78 | 86.88 |

## 3. 단일 스레드 QoS 정규화 비교

| Kernel | Unit | USER_INTERACTIVE | USER_INITIATED | DEFAULT | UTILITY | BACKGROUND |
| --- | --- | --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.650 (IQR 0.008, 1.00x) | 0.649 (IQR 0.002, 1.00x) | 0.649 (IQR 0.002, 1.00x) | 0.650 (IQR 0.007, 1.00x) | 0.649 (IQR 0.002, 1.00x) |
| `dep_int_shiftxor` | `ns_per_op` | 0.627 (IQR 0.000, 1.00x) | 0.627 (IQR 0.003, 1.00x) | 0.627 (IQR 0.000, 1.00x) | 0.627 (IQR 0.000, 1.00x) | 0.627 (IQR 0.001, 1.00x) |
| `indep_fp32_fma` | `gflops` | 109.951 (IQR 0.822, 1.00x) | 109.960 (IQR 0.101, 1.00x) | 109.846 (IQR 0.277, 1.00x) | 109.855 (IQR 0.170, 1.00x) | 109.932 (IQR 0.133, 1.00x) |
| `indep_int64_alu` | `gsteps_per_s` | 9.242 (IQR 0.138, 1.00x) | 9.452 (IQR 0.300, 1.02x) | 9.188 (IQR 0.191, 0.99x) | 9.161 (IQR 0.191, 0.99x) | 9.160 (IQR 0.204, 0.99x) |

## 4. 간섭 원인 분해 (`interference_breakdown`, Exp 1G — 전경 `USER_INTERACTIVE` 1T)

| Working Set | bg_none | bg_p4_compute | bg_p4_stream | bg_e6_stream |
| --- | --- | --- | --- | --- |
| `32KB` | 1.26 ns | 1.34 ns (+6.9%) | 1.34 ns (+6.9%) | 1.25 ns (-0.1%) |
| `64KB` | 1.26 ns | 1.39 ns (+10.9%) | 1.39 ns (+10.5%) | 1.25 ns (-0.1%) |
| `80KB` | 1.26 ns | 4.98 ns (+296.6%) | 5.65 ns (+350.2%) | 1.25 ns (-0.1%) |
| `112KB` | 1.26 ns | 5.74 ns (+356.4%) | 6.34 ns (+404.1%) | 1.26 ns (-0.1%) |
| `256KB` | 2.84 ns | 6.41 ns (+125.6%) | 6.90 ns (+142.9%) | 2.82 ns (-0.8%) |
| `4MB` | 6.61 ns | 7.22 ns (+9.3%) | 8.43 ns (+27.7%) | 6.80 ns (+3.0%) |
| `16MB` | 7.25 ns | 14.03 ns (+93.4%) | 164.80 ns (+2172.3%) | 7.51 ns (+3.5%) |
| `32MB` | 35.59 ns | 37.31 ns (+4.8%) | 164.54 ns (+362.3%) | 36.57 ns (+2.7%) |

## 5. CPU ↔ Metal GPU 통일 메모리 동시 경합 (`coexec`, Exp 2A–2C)

### 5.1 동시 Triad 대역폭 (`dual_stream_bw`)
| CPU Workload | CPU QoS | CPU Threads | GPU Workload | CPU BW (GB/s) | GPU BW (GB/s) | Combined BW (GB/s) |
| --- | --- | --- | --- | --- | --- | --- |
| `none` | `N/A` | `0` | `gpu_stream_triad` | N/A | 149.47 (IQR 0.19) | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `none` | 130.82 (IQR 2.18) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `gpu_stream_triad` | 59.59 (IQR 0.26) | 91.63 (IQR 0.19) | 151.19 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `none` | 133.33 (IQR 8.85) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `gpu_stream_triad` | 57.40 (IQR 0.06) | 94.59 (IQR 0.06) | 152.02 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `none` | 132.01 (IQR 0.61) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `gpu_stream_triad` | 56.32 (IQR 0.14) | 95.18 (IQR 0.34) | 151.46 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `none` | 136.02 (IQR 0.60) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `gpu_stream_triad` | 66.61 (IQR 1.28) | 78.71 (IQR 1.42) | 145.40 |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `none` | 26.47 (IQR 0.05) | N/A | N/A |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `gpu_stream_triad` | 20.43 (IQR 0.15) | 123.36 (IQR 0.30) | 143.72 |

### 5.2 GPU 배경 부하 vs 전경 CPU (`gpu_bg_vs_cpu_fg`)
| CPU Victim | Unit | none | gpu_stream_triad | mps_sgemm_fp32 |
| --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.65 | 0.65 (-0.1%) | 0.65 (-0.2%) |
| `indep_fp32_fma` | `gflops` | 109.92 | 108.83 (-1.0%) | 109.95 (+0.0%) |
| `chase_4mb` | `ns_per_hop` | 6.82 | 6.83 (+0.2%) | 6.81 (-0.2%) |
| `chase_16mb` | `ns_per_hop` | 10.94 | 10.73 (-2.0%) | 11.27 (+3.0%) |
| `chase_32mb` | `ns_per_hop` | 26.51 | 90.58 (+241.7%) | 50.02 (+88.7%) |

### 5.3 CPU 메모리 스트리밍 vs GPU `MPSMatrixMultiplication` (`cpu_bg_vs_gpu_gemm`)
| GEMM N | none | cpu_stream_ui_2t | cpu_stream_ui_6t | cpu_stream_bg_6t |
| --- | --- | --- | --- | --- |
| `2048` | 4872.1 GF/s | 3598.3 GF/s (-26.1%) | 3592.7 GF/s (-26.3%) | 4819.9 GF/s (-1.1%) |
| `4096` | 4866.4 GF/s | 2737.7 GF/s (-43.7%) | 2808.1 GF/s (-42.3%) | 4716.6 GF/s (-3.1%) |

## 6. 통일 메모리 Roofline & Accelerate/GPU 피크 (Exp 3A–3B)

- Roofline 플롯: `roofline_pm_v3.png`
- CPU STREAM 최대: `145.22 GB/s` / Metal GPU STREAM 최대: `149.48 GB/s`
- CPU NEON FP32 피크 (동적 분배, 24-스트림): `N/A` / 고정 작업량 (12-스트림, 가장 느린 코어에 묶인 하한): `620.01 GFLOP/s`
- CPU Accelerate MT SGEMM 최대: `2247.99 GFLOP/s` / Parallel SGEMM 최대: `N/A`
- Metal GPU `gpu_fp32_fma_peak`: `4341.23 GFLOP/s` / `gpu_fp16_fma_peak`: `8282.95 GFLOP/s`
- Metal GPU `mps_sgemm` (FP32) 최대: `4876.66 GFLOP/s` / `mps_hgemm` (FP16) 최대: `20462.38 GFLOP/s`

### 6.1 Accelerate (`cblas_sgemm`) 스레딩·계층·병렬 스케일링

> **무효 행 주의**: 이 실행은 `BLASSetThreading`을 메인 스레드에만 적용해 `accelerate_sgemm_st`/`accelerate_sgemm_parallel`이 실제로는 멀티스레드로 동작했다. `_st`의 원본 `eff_cpu_threads=1.0`은 측정값이 아닌 상수라 `N/A`로 표기한다. 유효한 값은 `roofline_cpu_clean_r1~r3`를 사용한다.

| Kernel | Profile/QoS | Threads | N | Time Med (ms) | GFLOP/s Med | GFLOP/s IQR | eff_cpu_threads |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `0.153` | `1749.2` | `2.1` | `1.00` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `0.982` | `2186.4` | `4.7` | `1.96` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `7.642` | `2248.0` | `4.9` | `1.98` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `63.055` | `2179.7` | `2.0` | `1.99` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `0.982` | `2187.4` | `5.6` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `7.694` | `2232.9` | `10.9` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `0.991` | `2167.7` | `3.7` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `8.099` | `2121.1` | `45.3` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `1.136` | `1891.0` | `8.6` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `9.790` | `1754.8` | `8.9` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `0.972` | `2209.2` | `5.0` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `11.372` | `1510.7` | `893.9` | `N/A` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `3.942` | `2178.8` | `3.2` | `1.95` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `7.888` | `2178.0` | `43.1` | `3.13` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `12.235` | `2106.2` | `86.0` | `4.52` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `16.114` | `2132.3` | `71.5` | `5.32` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `28.558` | `1804.7` | `109.5` | `7.87` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `39.230` | `1751.7` | `69.4` | `9.52` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `63.556` | `1621.9` | `78.4` | `11.41` |

### 6.2 전체 Roofline 테이블
| Backend | Kernel | Timer/QoS | Threads | Problem Size | AI (FLOP/B) | Time Med (ms) | BW Med (GB/s) | GFLOP/s Med | freq_mhz | power_mw |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `1` | `134217728` | `0.000000` | `2.261416` | `118.702378` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `2` | `134217728` | `0.000000` | `1.882833` | `142.569976` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `6` | `134217728` | `0.000000` | `1.940417` | `138.339056` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `12` | `134217728` | `0.000000` | `1.980125` | `135.564904` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `1` | `134217728` | `0.125000` | `2.259459` | `118.805190` | `14.850649` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `2` | `134217728` | `0.125000` | `1.848458` | `145.221290` | `18.152661` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `6` | `134217728` | `0.125000` | `1.938792` | `138.455005` | `17.306876` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `12` | `134217728` | `0.125000` | `1.983250` | `135.351295` | `16.918912` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `1` | `134217728` | `0.083333` | `3.061708` | `131.512601` | `10.959383` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `2` | `134217728` | `0.083333` | `2.891083` | `139.274170` | `11.606181` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `6` | `134217728` | `0.083333` | `3.093959` | `130.141732` | `10.845144` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `12` | `134217728` | `0.083333` | `3.041667` | `132.379114` | `11.031593` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `1` | `134217728` | `0.166667` | `3.065250` | `131.360634` | `21.893439` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `2` | `134217728` | `0.166667` | `2.894084` | `139.129750` | `23.188292` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `6` | `134217728` | `0.166667` | `3.082167` | `130.639639` | `21.773273` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `12` | `134217728` | `0.166667` | `3.030916` | `132.848678` | `22.141446` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `1` | `20000000` | `15000000.000000` | `17.482792` | `0.000007` | `109.822276` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `2` | `20000000` | `15000000.000000` | `17.660000` | `0.000014` | `217.440544` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `6` | `20000000` | `15000000.000000` | `24.599750` | `0.000031` | `468.297442` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `12` | `20000000` | `15000000.000000` | `37.160750` | `0.000041` | `620.009015` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `256` | `42.666667` | `0.019458` | `40.416898` | `1724.454312` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `512` | `85.333333` | `0.153750` | `20.460020` | `1745.921665` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `1024` | `170.666667` | `1.001875` | `12.559363` | `2143.464652` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `2048` | `341.333333` | `7.618959` | `6.606106` | `2254.884058` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `4096` | `682.666667` | `63.083917` | `3.191409` | `2178.668669` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `85.333333` | `0.153458` | `20.498951` | `1749.243806` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `170.666667` | `0.982209` | `12.810829` | `2186.381562` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `341.333333` | `7.642333` | `6.585901` | `2247.987517` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `682.666667` | `63.054750` | `3.192885` | `2179.676447` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `170.666667` | `0.981750` | `12.816819` | `2187.403767` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `341.333333` | `7.693833` | `6.541817` | `2232.940224` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `170.666667` | `0.990666` | `12.701467` | `2167.717120` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `341.333333` | `8.099334` | `6.214295` | `2121.145910` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `170.666667` | `1.135625` | `11.080165` | `1891.014770` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `341.333333` | `9.790166` | `5.141041` | `1754.808773` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `170.666667` | `0.972042` | `12.944823` | `2209.249855` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `341.333333` | `11.372083` | `4.425895` | `1510.705575` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `170.666667` | `3.942417` | `12.766698` | `2178.849825` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `170.666667` | `7.887833` | `12.761844` | `2178.021414` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `170.666667` | `12.235458` | `12.340768` | `2106.157675` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `170.666667` | `16.114208` | `12.493732` | `2132.263551` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `170.666667` | `28.558417` | `10.574462` | `1804.708137` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `170.666667` | `39.230083` | `10.263888` | `1751.703577` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `170.666667` | `63.556167` | `9.503087` | `1621.860159` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_copy` | `GPU_TS` | `1` | `134217728` | `0.000000` | `1.809750` | `148.327369` | `0.000000` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_triad` | `GPU_TS` | `1` | `134217728` | `0.166667` | `2.693750` | `149.476820` | `24.912803` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `512` | `85.333333` | `0.061625` | `51.046293` | `4355.950351` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `1024` | `170.666667` | `0.446875` | `28.157565` | `4805.557840` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `2048` | `341.333333` | `3.522875` | `14.287095` | `4876.661598` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `4096` | `682.666667` | `28.302625` | `7.113354` | `4856.049692` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp32_fma_peak` | `GPU_TS` | `1` | `4096` | `4194304.000000` | `15.829500` | `0.001035` | `4341.228512` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp16_fma_peak` | `GPU_TS` | `1` | `4096` | `8388608.000000` | `8.296500` | `0.000987` | `8282.947849` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `512` | `170.666667` | `0.017083` | `92.070066` | `15713.291339` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `1024` | `341.333333` | `0.114750` | `54.827503` | `18714.454343` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `2048` | `682.666667` | `0.839583` | `29.974183` | `20462.375328` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `4096` | `1365.333333` | `7.326500` | `13.739616` | `18759.155607` | `N/A` | `N/A` |

## 7. 미검증 / 한계 항목

- 실제 클러스터 거주율, 클럭 주파수(MHz), 소비 전력(mW)은 `sudo powermetrics` 미실행으로 **미측정(`N/A`)**이다.
- STREAM 대역폭은 명목 트래픽 기준이며 Write-Allocate 및 SLC 적중률 보정이 포함되지 않았다.
- 장시간 열 스로틀링 곡선 및 다중 프로세스 재시작 간 분산(CV)은 별도 반복 실험 전까지 미검증이다.
