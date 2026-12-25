# `m6-arch-bench` 분석 요약 (`v3_r3`)

> **증거 구분 원칙**: 본 보고서는 실측 수치(CSV/JSON)와 캐시·처리량 지문 기반 **추론**을 분리한다. `sudo powermetrics` 미실행 시 주파수/전력/클러스터 거주율은 `N/A`로 유지한다.

## 1. 실행 환경 및 위생 메타데이터

- **SoC / OS**: `Apple M6` / macOS `27.3.1`
- **Topology**: `hw.ncpu=12`, `hw.nperflevels=3`, `cacheline=128B`, `tbfreq=24000000Hz` (`numer/denom=125/3`)
- **Run ID / Mode / Timestamp**: `cpu_tiers_full_20261225T125354Z` / `full` / `2026-12-25T12:53:54Z`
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

- 캐시 계층 곡선 플롯: `cache_tiers_v3_r3.png`

### 2.1 연산 지연시간/처리량
| Profile | Probe QoS | dep_fp32 (ns) | dep_int (ns) | indep_fp32 (GF/s) | indep_int64 (Gs/s) |
| --- | --- | --- | --- | --- | --- |
| `occ0_ui` | `USER_INTERACTIVE` | 0.662 (IQR 0.004) | 0.638 (IQR 0.005) | 107.353 (IQR 2.125) | 8.896 (IQR 0.093) |
| `occ2ui_init` | `USER_INITIATED` | 0.729 (IQR 0.104) | 0.667 (IQR 0.002) | 96.065 (IQR 20.776) | 8.922 (IQR 0.343) |
| `occ2ui_def` | `DEFAULT` | 0.706 (IQR 0.043) | 0.669 (IQR 0.005) | 102.259 (IQR 13.636) | 8.489 (IQR 0.640) |
| `occ2ui_bg` | `BACKGROUND` | 0.732 (IQR 0.072) | 0.673 (IQR 0.007) | 93.510 (IQR 16.352) | 8.652 (IQR 0.671) |
| `occ6ui_util` | `UTILITY` | 0.798 (IQR 0.069) | 0.673 (IQR 0.008) | 81.278 (IQR 0.144) | 8.059 (IQR 0.880) |

### 2.2 캐시 경계 지문 (`ns_per_hop`)
| Profile | Inferred Tier (Heuristic) | Evidence | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB | 32MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `occ0_ui` | Super candidate (L1D<=128KB) | base=1.28ns, L1_jump=160KB, L2_jump=20MB | 1.26 | 1.26 | 1.26 | 1.26 | 1.26 | 1.31 | 2.43 | 6.85 | 7.16 | 7.49 | 8.16 | 14.60 | 20.30 | 56.84 |
| `occ2ui_init` | Super candidate (L1D<=128KB) | base=1.34ns, L1_jump=160KB, L2_jump=20MB | 1.34 | 1.34 | 1.34 | 1.38 | 1.42 | 1.47 | 3.18 | 7.25 | 7.66 | 7.69 | 9.55 | 15.36 | 21.15 | 36.55 |
| `occ2ui_def` | Super candidate (L1D<=128KB) | base=1.37ns, L1_jump=160KB, L2_jump=20MB | 1.34 | 1.37 | 1.39 | 1.47 | 1.46 | 1.63 | 2.92 | 7.17 | 7.67 | 7.83 | 9.14 | 16.78 | 23.33 | 60.30 |
| `occ2ui_bg` | Super candidate (L1D<=128KB) | base=1.35ns, L1_jump=160KB, L2_jump=16MB | 1.34 | 1.35 | 1.40 | 1.34 | 1.34 | 1.42 | 3.08 | 7.25 | 7.73 | 8.13 | 11.56 | 16.77 | 22.04 | 36.12 |
| `occ6ui_util` | Performance candidate (L1D<=64KB) | base=1.38ns, L1_jump=80KB, L2_jump=16MB | 1.34 | 1.38 | 2.42 | 2.29 | 2.16 | 2.82 | 3.78 | 7.14 | 7.88 | 8.52 | 20.20 | 16.91 | 29.31 | 60.20 |

### 2.3 동시 6-스레드 무할당 계층 지문 (`parallel_tier_fingerprint`, Exp 1H)

| Thread Label | QoS | indep_fp32 (GF/s) | Inferred Tier | L1/L2 Step | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `par6_bg_t0` | `BACKGROUND` | `109.5` | Super candidate (L1D<=128KB) | base=1.26ns, L1_jump=160KB, L2_jump=20MB | 1.26 | 1.26 | 1.25 | 1.26 | 1.27 | 1.32 | 2.43 | 6.75 | 7.29 | 7.52 | 7.83 | 14.38 | 22.99 |
| `par6_bg_t1` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.34ns, L1_jump=112KB, L2_jump=12MB | 5.28 | 5.34 | 5.37 | 3.52 | 15.13 | 18.03 | 18.16 | 79.12 | 122.89 | 119.54 | 122.64 | 125.39 | 132.03 |
| `par6_bg_t2` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.30ns, L1_jump=112KB, L2_jump=12MB | 5.25 | 5.26 | 5.36 | 3.57 | 15.17 | 18.31 | 18.54 | 78.93 | 122.95 | 119.90 | 123.63 | 125.91 | 132.30 |
| `par6_bg_t3` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.30ns, L1_jump=112KB, L2_jump=12MB | 5.25 | 5.30 | 5.30 | 3.52 | 14.93 | 17.97 | 17.84 | 85.55 | 122.93 | 118.95 | 123.25 | 125.64 | 135.42 |
| `par6_bg_t4` | `BACKGROUND` | `10.7` | Efficiency candidate (L1D<=96KB) | base=5.34ns, L1_jump=112KB, L2_jump=12MB | 5.27 | 5.34 | 5.33 | 3.32 | 15.52 | 18.12 | 17.08 | 80.67 | 121.87 | 119.72 | 123.35 | 126.42 | 132.30 |
| `par6_bg_t5` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.32ns, L1_jump=112KB, L2_jump=12MB | 5.27 | 5.32 | 5.39 | 3.21 | 15.23 | 18.35 | 17.81 | 22.93 | 122.11 | 119.85 | 124.11 | 125.26 | 131.99 |
| `par6_ui_t0` | `USER_INTERACTIVE` | `88.0` | Super candidate (L1D<=128KB) | base=1.40ns, L1_jump=128KB, L2_jump=12MB | 1.34 | 1.40 | 1.82 | 1.83 | 1.65 | 2.31 | 3.37 | 8.55 | 83.26 | 80.41 | 87.70 | 87.30 | 87.50 |
| `par6_ui_t1` | `USER_INTERACTIVE` | `81.2` | Efficiency candidate (L1D<=96KB) | base=1.43ns, L1_jump=96KB, L2_jump=12MB | 1.34 | 1.43 | 1.72 | 2.22 | 2.69 | 2.08 | 5.61 | 7.51 | 82.19 | 80.51 | 87.18 | 87.43 | 87.49 |
| `par6_ui_t2` | `USER_INTERACTIVE` | `81.3` | Ambiguous (non-monotonic: tier migration) | base=1.42ns, L1_jump=80KB, L2_jump=12MB | 1.35 | 1.42 | 2.25 | 2.06 | 2.55 | 1.80 | 3.81 | 7.90 | 83.29 | 79.90 | 87.47 | 87.22 | 87.57 |
| `par6_ui_t3` | `USER_INTERACTIVE` | `93.8` | Ambiguous (non-monotonic: tier migration) | base=1.41ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.41 | 3.13 | 2.27 | 1.45 | 2.29 | 4.10 | 8.19 | 83.96 | 80.19 | 87.43 | 87.41 | 87.56 |
| `par6_ui_t4` | `USER_INTERACTIVE` | `93.3` | Efficiency candidate (L1D<=96KB) | base=1.40ns, L1_jump=112KB, L2_jump=12MB | 1.34 | 1.40 | 1.80 | 1.36 | 3.02 | 2.04 | 4.44 | 7.44 | 83.65 | 80.19 | 87.60 | 87.42 | 87.06 |
| `par6_ui_t5` | `USER_INTERACTIVE` | `82.3` | Ambiguous (non-monotonic: tier migration) | base=1.44ns, L1_jump=80KB, L2_jump=12MB | 1.35 | 1.44 | 3.82 | 1.44 | 2.40 | 3.24 | 4.68 | 8.65 | 83.75 | 79.91 | 87.40 | 87.40 | 87.62 |

## 3. 단일 스레드 QoS 정규화 비교

| Kernel | Unit | USER_INTERACTIVE | USER_INITIATED | DEFAULT | UTILITY | BACKGROUND |
| --- | --- | --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.655 (IQR 0.005, 1.00x) | 0.651 (IQR 0.004, 0.99x) | 0.653 (IQR 0.007, 1.00x) | 0.653 (IQR 0.005, 1.00x) | 0.652 (IQR 0.004, 1.00x) |
| `dep_int_shiftxor` | `ns_per_op` | 0.631 (IQR 0.005, 1.00x) | 0.630 (IQR 0.005, 1.00x) | 0.631 (IQR 0.003, 1.00x) | 0.631 (IQR 0.004, 1.00x) | 0.631 (IQR 0.003, 1.00x) |
| `indep_fp32_fma` | `gflops` | 109.327 (IQR 1.033, 1.00x) | 109.004 (IQR 1.385, 1.00x) | 109.354 (IQR 1.371, 1.00x) | 108.943 (IQR 1.461, 1.00x) | 109.222 (IQR 1.029, 1.00x) |
| `indep_int64_alu` | `gsteps_per_s` | 9.084 (IQR 0.090, 1.00x) | 9.100 (IQR 0.106, 1.00x) | 9.096 (IQR 0.082, 1.00x) | 9.105 (IQR 0.099, 1.00x) | 9.101 (IQR 0.125, 1.00x) |

## 4. 간섭 원인 분해 (`interference_breakdown`, Exp 1G — 전경 `USER_INTERACTIVE` 1T)

| Working Set | bg_none | bg_p4_compute | bg_p4_stream | bg_e6_stream |
| --- | --- | --- | --- | --- |
| `32KB` | 1.30 ns | 1.34 ns (+3.2%) | 1.36 ns (+4.5%) | 1.25 ns (-3.6%) |
| `64KB` | 1.27 ns | 1.39 ns (+9.8%) | 1.41 ns (+10.8%) | 1.26 ns (-1.0%) |
| `80KB` | 1.26 ns | 2.70 ns (+113.4%) | 3.01 ns (+138.5%) | 1.26 ns (-0.7%) |
| `112KB` | 1.27 ns | 3.27 ns (+158.4%) | 1.84 ns (+45.3%) | 1.26 ns (-0.9%) |
| `256KB` | 2.84 ns | 5.06 ns (+78.3%) | 5.56 ns (+96.0%) | 2.84 ns (-0.0%) |
| `4MB` | 6.81 ns | 7.27 ns (+6.7%) | 8.89 ns (+30.5%) | 6.84 ns (+0.4%) |
| `16MB` | 7.45 ns | 8.29 ns (+11.2%) | 167.06 ns (+2141.2%) | 7.96 ns (+6.8%) |
| `32MB` | 41.61 ns | 38.89 ns (-6.5%) | 165.74 ns (+298.3%) | 84.14 ns (+102.2%) |

## 5. CPU ↔ Metal GPU 통일 메모리 동시 경합 (`coexec`, Exp 2A–2C)

### 5.1 동시 Triad 대역폭 (`dual_stream_bw`)
| CPU Workload | CPU QoS | CPU Threads | GPU Workload | CPU BW (GB/s) | GPU BW (GB/s) | Combined BW (GB/s) |
| --- | --- | --- | --- | --- | --- | --- |
| `none` | `N/A` | `0` | `gpu_stream_triad` | N/A | 146.20 (IQR 3.24) | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `none` | 131.16 (IQR 2.71) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `gpu_stream_triad` | 57.85 (IQR 0.68) | 86.47 (IQR 1.73) | 144.61 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `none` | 135.42 (IQR 5.62) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `gpu_stream_triad` | 57.86 (IQR 0.90) | 91.22 (IQR 0.82) | 149.55 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `none` | 127.07 (IQR 0.79) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `gpu_stream_triad` | 58.45 (IQR 1.76) | 86.40 (IQR 6.29) | 146.14 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `none` | 133.21 (IQR 0.48) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `gpu_stream_triad` | 66.46 (IQR 2.04) | 78.01 (IQR 8.28) | 144.14 |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `none` | 28.67 (IQR 6.90) | N/A | N/A |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `gpu_stream_triad` | 19.91 (IQR 0.76) | 118.12 (IQR 3.06) | 137.83 |

### 5.2 GPU 배경 부하 vs 전경 CPU (`gpu_bg_vs_cpu_fg`)
| CPU Victim | Unit | none | gpu_stream_triad | mps_sgemm_fp32 |
| --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.65 | 0.65 (+0.4%) | 0.66 (+2.0%) |
| `indep_fp32_fma` | `gflops` | 109.60 | 109.18 (-0.4%) | 108.81 (-0.7%) |
| `chase_4mb` | `ns_per_hop` | 6.84 | 6.65 (-2.8%) | 6.93 (+1.3%) |
| `chase_16mb` | `ns_per_hop` | 20.32 | 85.16 (+319.0%) | 50.61 (+149.0%) |
| `chase_32mb` | `ns_per_hop` | 37.25 | 110.92 (+197.8%) | 75.20 (+101.9%) |

### 5.3 CPU 메모리 스트리밍 vs GPU `MPSMatrixMultiplication` (`cpu_bg_vs_gpu_gemm`)
| GEMM N | none | cpu_stream_ui_2t | cpu_stream_ui_6t | cpu_stream_bg_6t |
| --- | --- | --- | --- | --- |
| `2048` | 4868.5 GF/s | 3437.7 GF/s (-29.4%) | 3559.0 GF/s (-26.9%) | 4756.8 GF/s (-2.3%) |
| `4096` | 4273.9 GF/s | 2623.6 GF/s (-38.6%) | 2783.7 GF/s (-34.9%) | 4254.1 GF/s (-0.5%) |

## 6. 통일 메모리 Roofline & Accelerate/GPU 피크 (Exp 3A–3B)

- Roofline 플롯: `roofline_v3_r3.png`
- CPU STREAM 최대: `140.60 GB/s` / Metal GPU STREAM 최대: `150.38 GB/s`
- CPU NEON FP32 피크 (동적 분배, 24-스트림): `N/A` / 고정 작업량 (12-스트림, 가장 느린 코어에 묶인 하한): `616.94 GFLOP/s`
- CPU Accelerate MT SGEMM 최대: `2216.83 GFLOP/s` / Parallel SGEMM 최대: `N/A`
- Metal GPU `gpu_fp32_fma_peak`: `3844.88 GFLOP/s` / `gpu_fp16_fma_peak`: `7352.82 GFLOP/s`
- Metal GPU `mps_sgemm` (FP32) 최대: `4869.29 GFLOP/s` / `mps_hgemm` (FP16) 최대: `20122.83 GFLOP/s`

### 6.1 Accelerate (`cblas_sgemm`) 스레딩·계층·병렬 스케일링

> **무효 행 주의**: 이 실행은 `BLASSetThreading`을 메인 스레드에만 적용해 `accelerate_sgemm_st`/`accelerate_sgemm_parallel`이 실제로는 멀티스레드로 동작했다. `_st`의 원본 `eff_cpu_threads=1.0`은 측정값이 아닌 상수라 `N/A`로 표기한다. 유효한 값은 `roofline_cpu_audit_r1~r3`를 사용한다.

| Kernel | Profile/QoS | Threads | N | Time Med (ms) | GFLOP/s Med | GFLOP/s IQR | eff_cpu_threads |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `0.154` | `1746.4` | `18.7` | `1.00` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `0.981` | `2189.8` | `5.8` | `1.96` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `7.750` | `2216.8` | `20.0` | `1.98` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `63.994` | `2147.7` | `13.6` | `1.99` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `0.993` | `2163.3` | `53.8` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `7.780` | `2208.1` | `4.0` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `0.990` | `2169.0` | `43.6` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `8.004` | `2146.4` | `14.4` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `1.139` | `1885.8` | `34.2` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `9.713` | `1768.7` | `44.4` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `1.053` | `2038.6` | `1273.6` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `11.789` | `1457.3` | `605.0` | `N/A` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `3.984` | `2156.0` | `28.4` | `1.94` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `7.738` | `2220.1` | `57.2` | `3.15` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `12.321` | `2091.5` | `100.6` | `4.08` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `16.230` | `2117.0` | `118.9` | `5.36` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `29.556` | `1743.8` | `191.5` | `7.83` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `47.825` | `1436.9` | `50.7` | `9.50` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `71.964` | `1432.4` | `112.9` | `11.20` |

### 6.2 전체 Roofline 테이블
| Backend | Kernel | Timer/QoS | Threads | Problem Size | AI (FLOP/B) | Time Med (ms) | BW Med (GB/s) | GFLOP/s Med | freq_mhz | power_mw |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `1` | `134217728` | `0.000000` | `2.386125` | `112.498489` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `2` | `134217728` | `0.000000` | `1.909166` | `140.603518` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `6` | `134217728` | `0.000000` | `1.948834` | `137.741571` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `12` | `134217728` | `0.000000` | `1.977458` | `135.747741` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `1` | `134217728` | `0.125000` | `2.367875` | `113.365552` | `14.170694` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `2` | `134217728` | `0.125000` | `2.106292` | `127.444559` | `15.930570` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `6` | `134217728` | `0.125000` | `1.937250` | `138.565212` | `17.320651` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `12` | `134217728` | `0.125000` | `1.980667` | `135.527808` | `16.940976` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `1` | `134217728` | `0.083333` | `3.076292` | `130.889130` | `10.907428` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `2` | `134217728` | `0.083333` | `2.891958` | `139.232030` | `11.602669` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `6` | `134217728` | `0.083333` | `3.075666` | `130.915770` | `10.909648` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `12` | `134217728` | `0.083333` | `3.063250` | `131.446400` | `10.953867` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `1` | `134217728` | `0.166667` | `3.197542` | `125.925847` | `20.987641` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `2` | `134217728` | `0.166667` | `2.929750` | `137.436022` | `22.906004` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `6` | `134217728` | `0.166667` | `3.126583` | `128.783782` | `21.463964` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `12` | `134217728` | `0.166667` | `3.065500` | `131.349921` | `21.891654` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `1` | `20000000` | `15000000.000000` | `17.803750` | `0.000007` | `107.842449` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `2` | `20000000` | `15000000.000000` | `18.040583` | `0.000014` | `212.853432` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `6` | `20000000` | `15000000.000000` | `24.484667` | `0.000031` | `470.498537` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `12` | `20000000` | `15000000.000000` | `37.345459` | `0.000041` | `616.942478` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `256` | `42.666667` | `0.019500` | `40.329846` | `1720.740103` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `512` | `85.333333` | `0.154042` | `20.421236` | `1742.612119` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `1024` | `170.666667` | `0.990708` | `12.700929` | `2167.625222` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `2048` | `341.333333` | `7.862625` | `6.401380` | `2185.004268` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `4096` | `682.666667` | `64.915250` | `3.101376` | `2117.205949` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `85.333333` | `0.153709` | `20.465477` | `1746.387368` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `170.666667` | `0.980666` | `12.830986` | `2189.821660` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `341.333333` | `7.749750` | `6.494616` | `2216.828825` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `682.666667` | `63.994416` | `3.146002` | `2147.671032` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `170.666667` | `0.992709` | `12.675328` | `2163.255947` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `341.333333` | `7.780458` | `6.468983` | `2208.079419` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `170.666667` | `0.990083` | `12.708947` | `2168.993557` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `341.333333` | `8.003875` | `6.288410` | `2146.443964` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `170.666667` | `1.138750` | `11.049758` | `1885.825377` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `341.333333` | `9.713459` | `5.181640` | `1768.666464` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `170.666667` | `1.053417` | `11.944854` | `2038.588373` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `341.333333` | `11.788875` | `4.269419` | `1457.295050` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `170.666667` | `3.984250` | `12.632653` | `2155.972791` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `170.666667` | `7.738250` | `13.008535` | `2220.123307` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `170.666667` | `12.321084` | `12.255005` | `2091.520825` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `170.666667` | `16.230333` | `12.404341` | `2117.007603` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `170.666667` | `29.555792` | `10.217621` | `1743.807358` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `170.666667` | `47.825125` | `8.419281` | `1436.890687` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `170.666667` | `71.963791` | `8.392829` | `1432.376111` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_copy` | `GPU_TS` | `1` | `134217728` | `0.000000` | `1.785000` | `150.384009` | `0.000000` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_triad` | `GPU_TS` | `1` | `134217728` | `0.166667` | `2.692250` | `149.560102` | `24.926684` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `512` | `85.333333` | `0.061750` | `50.942960` | `4347.132572` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `1024` | `170.666667` | `0.446583` | `28.175955` | `4808.696355` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `2048` | `341.333333` | `3.528208` | `14.265498` | `4869.289904` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `4096` | `682.666667` | `32.139625` | `6.264124` | `4276.308558` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp32_fma_peak` | `GPU_TS` | `1` | `4096` | `4194304.000000` | `17.873000` | `0.000917` | `3844.876446` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp16_fma_peak` | `GPU_TS` | `1` | `4096` | `8388608.000000` | `9.346000` | `0.000877` | `7352.822244` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `512` | `170.666667` | `0.017250` | `91.180520` | `15561.475365` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `1024` | `341.333333` | `0.113583` | `55.390663` | `18906.679783` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `2048` | `682.666667` | `0.853750` | `29.476807` | `20122.833345` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `4096` | `1365.333333` | `8.358125` | `12.043765` | `16443.754262` | `N/A` | `N/A` |

## 7. 미검증 / 한계 항목

- 실제 클러스터 거주율, 클럭 주파수(MHz), 소비 전력(mW)은 `sudo powermetrics` 미실행으로 **미측정(`N/A`)**이다.
- STREAM 대역폭은 명목 트래픽 기준이며 Write-Allocate 및 SLC 적중률 보정이 포함되지 않았다.
- 장시간 열 스로틀링 곡선 및 다중 프로세스 재시작 간 분산(CV)은 별도 반복 실험 전까지 미검증이다.
