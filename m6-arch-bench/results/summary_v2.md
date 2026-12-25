# `m6-arch-bench` 분석 요약 (`v2`)

> **증거 구분 원칙**: 본 보고서는 실측 수치(CSV/JSON)와 캐시·처리량 지문 기반 **추론**을 분리한다. `sudo powermetrics` 미실행 시 주파수/전력/클러스터 거주율은 `N/A`로 유지한다.

## 1. 실행 환경 및 위생 메타데이터

- **SoC / OS**: `Apple M6` / macOS `27.3.1`
- **Topology**: `hw.ncpu=12`, `hw.nperflevels=3`, `cacheline=128B`, `tbfreq=24000000Hz` (`numer/denom=125/3`)
- **Run ID / Mode / Timestamp**: `cpu_tiers_full_20261225T123805Z` / `full` / `2026-12-25T12:38:05Z`
- **Git**: `commit=5289f69`, `dirty=True`
- **Power**: `ac_power=AC Power`, `low_power_mode=0`
- **Swap (`vm.swapusage`)**: start `0.38 / 1024.00 MB` → end `0.38 / 1024.00 MB`
- **PMU (`freq_mhz` / `power_mw`)**: `N/A` / `N/A`

| Perflevel | Name | Cores | L1I | L1D | L2 | cpusperl2 | sharesl2 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `0` | `Super` | `2` | 192KB | 128KB | 20MB | `2` | `2` |
| `1` | `Performance` | `4` | 128KB | 64KB | 20MB | `4` | `1` |
| `2` | `Efficiency` | `6` | 160KB | 96KB | 8MB | `6` | `N/A` |

## 2. 점유 기반 계층 지문 포착 (`occupancy_tier_probe`, Exp 1F)

- 캐시 계층 곡선 플롯: `cache_tiers_v2.png`

### 2.1 연산 지연시간/처리량
| Profile | Probe QoS | dep_fp32 (ns) | dep_int (ns) | indep_fp32 (GF/s) | indep_int64 (Gs/s) |
| --- | --- | --- | --- | --- | --- |
| `occ0_ui` | `USER_INTERACTIVE` | 0.654 (IQR 0.008) | 0.631 (IQR 0.003) | 113.965 (IQR 1.885) | 9.467 (IQR 0.110) |
| `occ2ui_init` | `USER_INITIATED` | 0.722 (IQR 0.045) | 0.668 (IQR 0.001) | 105.129 (IQR 13.453) | 8.729 (IQR 0.558) |
| `occ2ui_def` | `DEFAULT` | 0.722 (IQR 0.034) | 0.667 (IQR 0.006) | 101.113 (IQR 12.341) | 8.490 (IQR 0.725) |
| `occ2ui_bg` | `BACKGROUND` | 0.745 (IQR 0.047) | 0.669 (IQR 0.004) | 104.309 (IQR 6.216) | 8.931 (IQR 0.484) |
| `occ6ui_util` | `UTILITY` | 0.818 (IQR 0.077) | 0.672 (IQR 0.009) | 81.267 (IQR 14.570) | 7.988 (IQR 0.548) |

### 2.2 캐시 경계 지문 (`ns_per_hop`)
| Profile | Inferred Tier (Heuristic) | Evidence | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB | 32MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `occ0_ui` | Super candidate (L1D<=128KB) | base=1.26ns, L1_jump=160KB, L2_jump=20MB | 1.26 | 1.26 | 1.26 | 1.27 | 1.26 | 1.31 | 2.42 | 6.79 | 7.10 | 7.32 | 7.43 | 11.37 | 19.20 | 37.28 |
| `occ2ui_init` | Super candidate (L1D<=128KB) | base=1.37ns, L1_jump=160KB, L2_jump=20MB | 1.33 | 1.37 | 1.71 | 1.34 | 1.34 | 1.39 | 2.60 | 7.21 | 7.57 | 7.76 | 8.41 | 15.95 | 20.89 | 38.18 |
| `occ2ui_def` | Super candidate (L1D<=128KB) | base=1.35ns, L1_jump=128KB, L2_jump=16MB | 1.33 | 1.35 | 1.41 | 1.34 | 1.35 | 2.06 | 3.26 | 7.31 | 7.67 | 7.95 | 10.18 | 36.70 | 67.01 | 38.02 |
| `occ2ui_bg` | Super candidate (L1D<=128KB) | base=1.34ns, L1_jump=160KB, L2_jump=20MB | 1.34 | 1.34 | 1.38 | 1.38 | 1.39 | 1.43 | 2.95 | 7.17 | 7.70 | 7.98 | 8.45 | 15.41 | 19.96 | 37.88 |
| `occ6ui_util` | Ambiguous (non-monotonic: tier migration) | base=1.40ns, L1_jump=80KB, L2_jump=16MB | 1.38 | 1.40 | 2.62 | 2.96 | 1.34 | 1.41 | 4.67 | 7.41 | 7.67 | 8.18 | 11.93 | 16.44 | 31.38 | 40.18 |

### 2.3 동시 6-스레드 무할당 계층 지문 (`parallel_tier_fingerprint`, Exp 1H)

| Thread Label | QoS | indep_fp32 (GF/s) | Inferred Tier | L1/L2 Step | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `par6_bg_t0` | `BACKGROUND` | `112.1` | Super candidate (L1D<=128KB) | base=1.26ns, L1_jump=160KB, L2_jump=20MB | 1.26 | 1.25 | 1.26 | 1.26 | 1.26 | 1.30 | 2.41 | 6.79 | 7.17 | 7.25 | 7.82 | 13.69 | 24.42 |
| `par6_bg_t1` | `BACKGROUND` | `10.4` | Efficiency candidate (L1D<=96KB) | base=5.31ns, L1_jump=112KB, L2_jump=20MB | 5.29 | 5.31 | 5.32 | 5.62 | 15.22 | 12.67 | 18.48 | 94.45 | 121.86 | 118.69 | 125.18 | 132.89 | 132.59 |
| `par6_bg_t2` | `BACKGROUND` | `10.4` | Efficiency candidate (L1D<=96KB) | base=5.33ns, L1_jump=112KB, L2_jump=20MB | 5.31 | 5.33 | 5.36 | 5.63 | 14.83 | 13.86 | 20.00 | 96.87 | 122.47 | 119.23 | 124.12 | 137.54 | 131.71 |
| `par6_bg_t3` | `BACKGROUND` | `10.4` | Efficiency candidate (L1D<=96KB) | base=5.32ns, L1_jump=112KB, L2_jump=16MB | 5.30 | 5.32 | 5.35 | 5.65 | 15.05 | 12.53 | 19.25 | 89.57 | 122.00 | 117.41 | 124.12 | 133.84 | 131.64 |
| `par6_bg_t4` | `BACKGROUND` | `10.4` | Efficiency candidate (L1D<=96KB) | base=5.29ns, L1_jump=112KB, L2_jump=20MB | 5.28 | 5.29 | 5.37 | 5.61 | 15.68 | 13.29 | 17.85 | 93.50 | 123.06 | 120.43 | 123.54 | 132.48 | 131.35 |
| `par6_bg_t5` | `BACKGROUND` | `10.5` | Efficiency candidate (L1D<=96KB) | base=5.32ns, L1_jump=112KB, L2_jump=20MB | 5.30 | 5.32 | 5.31 | 5.58 | 15.45 | 12.11 | 19.33 | 95.14 | 122.54 | 119.35 | 124.82 | 132.70 | 129.87 |
| `par6_ui_t0` | `USER_INTERACTIVE` | `90.8` | Ambiguous (non-monotonic: tier migration) | base=1.40ns, L1_jump=80KB, L2_jump=12MB | 1.36 | 1.40 | 2.42 | 3.87 | 3.34 | 1.43 | 3.88 | 7.62 | 83.96 | 80.58 | 88.42 | 87.81 | 87.74 |
| `par6_ui_t1` | `USER_INTERACTIVE` | `83.5` | Efficiency candidate (L1D<=96KB) | base=1.41ns, L1_jump=112KB, L2_jump=12MB | 1.35 | 1.41 | 1.53 | 1.64 | 3.19 | 4.56 | 4.93 | 7.60 | 83.60 | 80.77 | 88.17 | 87.37 | 87.31 |
| `par6_ui_t2` | `USER_INTERACTIVE` | `81.2` | Ambiguous (non-monotonic: tier migration) | base=1.38ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.38 | 4.19 | 5.80 | 3.60 | 1.59 | 4.22 | 7.83 | 83.91 | 80.94 | 88.57 | 87.13 | 87.46 |
| `par6_ui_t3` | `USER_INTERACTIVE` | `99.8` | Ambiguous (non-monotonic: tier migration) | base=1.43ns, L1_jump=80KB, L2_jump=12MB | 1.35 | 1.43 | 3.40 | 2.44 | 1.46 | 2.97 | 4.06 | 7.78 | 84.33 | 81.55 | 87.77 | 87.28 | 87.56 |
| `par6_ui_t4` | `USER_INTERACTIVE` | `82.5` | Ambiguous (non-monotonic: tier migration) | base=1.43ns, L1_jump=96KB, L2_jump=12MB | 1.35 | 1.43 | 1.73 | 2.44 | 1.67 | 3.29 | 4.87 | 7.82 | 83.99 | 81.16 | 88.31 | 87.39 | 87.07 |
| `par6_ui_t5` | `USER_INTERACTIVE` | `86.0` | Ambiguous (non-monotonic: tier migration) | base=1.43ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.43 | 3.44 | 1.42 | 3.82 | 2.08 | 5.78 | 7.67 | 84.11 | 81.03 | 88.08 | 87.40 | 87.49 |

## 4. 간섭 원인 분해 (`interference_breakdown`, Exp 1G — 전경 `USER_INTERACTIVE` 1T)

| Working Set | bg_none | bg_p4_compute | bg_p4_stream | bg_e6_stream |
| --- | --- | --- | --- | --- |
| `32KB` | 1.26 ns | 1.34 ns (+6.5%) | 1.35 ns (+6.8%) | 1.25 ns (-0.6%) |
| `64KB` | 1.26 ns | 1.39 ns (+10.7%) | 1.41 ns (+11.9%) | 1.25 ns (-0.1%) |
| `80KB` | 1.26 ns | 4.92 ns (+291.5%) | 2.15 ns (+71.2%) | 1.26 ns (-0.1%) |
| `112KB` | 1.26 ns | 4.41 ns (+250.7%) | 2.09 ns (+66.2%) | 1.26 ns (-0.0%) |
| `256KB` | 2.84 ns | 4.32 ns (+52.1%) | 4.73 ns (+66.7%) | 2.88 ns (+1.4%) |
| `4MB` | 6.74 ns | 7.29 ns (+8.2%) | 9.17 ns (+36.1%) | 6.81 ns (+1.1%) |
| `16MB` | 7.43 ns | 12.82 ns (+72.5%) | 166.14 ns (+2135.7%) | 8.23 ns (+10.7%) |
| `32MB` | 31.57 ns | 57.08 ns (+80.8%) | 165.88 ns (+425.5%) | 63.54 ns (+101.3%) |

## 5. CPU ↔ Metal GPU 통일 메모리 동시 경합 (`coexec`, Exp 2A–2C)

### 5.1 동시 Triad 대역폭 (`dual_stream_bw`)
| CPU Workload | CPU QoS | CPU Threads | GPU Workload | CPU BW (GB/s) | GPU BW (GB/s) | Combined BW (GB/s) |
| --- | --- | --- | --- | --- | --- | --- |
| `none` | `N/A` | `0` | `gpu_stream_triad` | N/A | 148.02 (IQR 1.98) | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `none` | 126.58 (IQR 0.67) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `gpu_stream_triad` | 57.65 (IQR 1.76) | 89.64 (IQR 1.87) | 148.01 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `none` | 138.99 (IQR 4.12) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `gpu_stream_triad` | 60.78 (IQR 6.80) | 79.12 (IQR 2.07) | 140.50 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `none` | 119.09 (IQR 4.12) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `gpu_stream_triad` | 59.02 (IQR 2.03) | 85.63 (IQR 7.08) | 144.88 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `none` | 128.43 (IQR 2.02) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `gpu_stream_triad` | 66.68 (IQR 1.95) | 73.60 (IQR 22.39) | 138.61 |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `none` | 26.74 (IQR 1.05) | N/A | N/A |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `gpu_stream_triad` | 20.45 (IQR 0.38) | 115.85 (IQR 5.21) | 135.40 |

### 5.2 GPU 배경 부하 vs 전경 CPU (`gpu_bg_vs_cpu_fg`)
| CPU Victim | Unit | none | gpu_stream_triad | mps_sgemm_fp32 |
| --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.66 | 0.66 (+0.5%) | 0.65 (-1.6%) |
| `indep_fp32_fma` | `gflops` | 111.57 | 110.24 (-1.2%) | 111.86 (+0.3%) |
| `chase_4mb` | `ns_per_hop` | 6.82 | 6.81 (-0.1%) | 6.66 (-2.3%) |
| `chase_16mb` | `ns_per_hop` | 7.54 | 13.74 (+82.3%) | 8.31 (+10.3%) |
| `chase_32mb` | `ns_per_hop` | 44.77 | 129.76 (+189.8%) | 71.12 (+58.9%) |

### 5.3 CPU 메모리 스트리밍 vs GPU `MPSMatrixMultiplication` (`cpu_bg_vs_gpu_gemm`)
| GEMM N | none | cpu_stream_ui_2t | cpu_stream_ui_6t | cpu_stream_bg_6t |
| --- | --- | --- | --- | --- |
| `2048` | 4873.0 GF/s | 3517.9 GF/s (-27.8%) | 3464.0 GF/s (-28.9%) | 4712.4 GF/s (-3.3%) |
| `4096` | 4300.5 GF/s | 2328.6 GF/s (-45.9%) | 2226.2 GF/s (-48.2%) | 4539.5 GF/s (+5.6%) |

## 6. 통일 메모리 Roofline & Accelerate/GPU 피크 (Exp 3A–3B)

- Roofline 플롯: `roofline_v2.png`
- CPU STREAM 최대: `142.81 GB/s` / Metal GPU STREAM 최대: `148.88 GB/s`
- CPU NEON FP32 피크 (동적 분배, 24-스트림): `N/A` / 고정 작업량 (12-스트림, 가장 느린 코어에 묶인 하한): `611.93 GFLOP/s`
- CPU Accelerate MT SGEMM 최대: `2183.60 GFLOP/s` / Parallel SGEMM 최대: `N/A`
- Metal GPU `gpu_fp32_fma_peak`: `3791.60 GFLOP/s` / `gpu_fp16_fma_peak`: `7339.21 GFLOP/s`
- Metal GPU `mps_sgemm` (FP32) 최대: `4872.97 GFLOP/s` / `mps_hgemm` (FP16) 최대: `20137.58 GFLOP/s`

### 6.1 Accelerate (`cblas_sgemm`) 스레딩·계층·병렬 스케일링

> **무효 행 주의**: 이 실행은 `BLASSetThreading`을 메인 스레드에만 적용해 `accelerate_sgemm_st`/`accelerate_sgemm_parallel`이 실제로는 멀티스레드로 동작했다. `_st`의 원본 `eff_cpu_threads=1.0`은 측정값이 아닌 상수라 `N/A`로 표기한다. 유효한 값은 `roofline_cpu_clean_r1~r3`를 사용한다.

| Kernel | Profile/QoS | Threads | N | Time Med (ms) | GFLOP/s Med | GFLOP/s IQR | eff_cpu_threads |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `0.153` | `1750.2` | `6.7` | `1.00` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `0.983` | `2183.6` | `11.2` | `1.95` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `7.890` | `2177.4` | `17.2` | `1.98` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `65.298` | `2104.8` | `40.3` | `1.99` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `0.985` | `2179.4` | `44.1` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `8.151` | `2107.8` | `62.9` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `1.017` | `2111.3` | `39.3` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `8.091` | `2123.3` | `36.6` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `1.135` | `1892.5` | `27.9` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `9.871` | `1740.5` | `24.7` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `0.989` | `2172.5` | `492.5` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `12.716` | `1351.1` | `595.5` | `N/A` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `3.994` | `2150.6` | `44.4` | `1.94` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `7.558` | `2273.1` | `60.6` | `3.31` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `12.345` | `2087.5` | `98.1` | `4.18` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `17.128` | `2006.1` | `101.4` | `5.27` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `31.842` | `1618.6` | `119.7` | `7.98` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `47.205` | `1455.8` | `83.5` | `9.37` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `74.284` | `1387.6` | `57.6` | `11.00` |

### 6.2 전체 Roofline 테이블
| Backend | Kernel | Timer/QoS | Threads | Problem Size | AI (FLOP/B) | Time Med (ms) | BW Med (GB/s) | GFLOP/s Med | freq_mhz | power_mw |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `1` | `134217728` | `0.000000` | `2.531583` | `106.034626` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `2` | `134217728` | `0.000000` | `1.930917` | `139.019676` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `6` | `134217728` | `0.000000` | `2.012750` | `133.367510` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `12` | `134217728` | `0.000000` | `1.976166` | `135.836491` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `1` | `134217728` | `0.125000` | `2.289083` | `117.267681` | `14.658460` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `2` | `134217728` | `0.125000` | `1.879625` | `142.813304` | `17.851663` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `6` | `134217728` | `0.125000` | `1.952458` | `137.485905` | `17.185738` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `12` | `134217728` | `0.125000` | `1.965625` | `136.564938` | `17.070617` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `1` | `134217728` | `0.083333` | `3.188666` | `126.276375` | `10.523031` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `2` | `134217728` | `0.083333` | `3.033834` | `132.720902` | `11.060075` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `6` | `134217728` | `0.083333` | `3.221208` | `125.000678` | `10.416723` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `12` | `134217728` | `0.083333` | `3.110834` | `129.435767` | `10.786314` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `1` | `134217728` | `0.166667` | `3.285500` | `122.554614` | `20.425769` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `2` | `134217728` | `0.166667` | `3.087917` | `130.396375` | `21.732729` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `6` | `134217728` | `0.166667` | `3.179500` | `126.640410` | `21.106735` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `12` | `134217728` | `0.166667` | `3.066667` | `131.299937` | `21.883323` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `1` | `20000000` | `15000000.000000` | `17.667458` | `0.000007` | `108.674377` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `2` | `20000000` | `15000000.000000` | `17.914333` | `0.000014` | `214.353501` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `6` | `20000000` | `15000000.000000` | `25.135292` | `0.000031` | `458.319720` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `12` | `20000000` | `15000000.000000` | `37.651416` | `0.000041` | `611.929177` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `256` | `42.666667` | `0.019500` | `40.329846` | `1720.740103` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `512` | `85.333333` | `0.151917` | `20.706886` | `1766.987605` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `1024` | `170.666667` | `1.000750` | `12.573482` | `2145.874242` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `2048` | `341.333333` | `8.114541` | `6.202649` | `2117.170791` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `4096` | `682.666667` | `65.053334` | `3.094793` | `2112.711909` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `85.333333` | `0.153375` | `20.510044` | `1750.190422` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `170.666667` | `0.983458` | `12.794560` | `2183.604839` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `341.333333` | `7.889958` | `6.379204` | `2177.434808` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `682.666667` | `65.298250` | `3.083185` | `2104.787701` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `170.666667` | `0.985375` | `12.769668` | `2179.356740` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `341.333333` | `8.150667` | `6.175157` | `2107.786907` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `170.666667` | `1.017125` | `12.371058` | `2111.327170` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `341.333333` | `8.091000` | `6.220696` | `2123.330761` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `170.666667` | `1.134750` | `11.088709` | `1892.472922` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `341.333333` | `9.870917` | `5.098984` | `1740.453211` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `170.666667` | `0.988500` | `12.729299` | `2172.467019` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `341.333333` | `12.715750` | `3.958213` | `1351.070065` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `170.666667` | `3.994208` | `12.601158` | `2150.597713` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `170.666667` | `7.557792` | `13.319141` | `2273.133368` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `170.666667` | `12.344541` | `12.231718` | `2087.546534` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `170.666667` | `17.127959` | `11.754266` | `2006.061456` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `170.666667` | `31.842042` | `9.483999` | `1618.602461` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `170.666667` | `47.204958` | `8.529892` | `1455.768200` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `170.666667` | `74.283917` | `8.130694` | `1387.638392` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_copy` | `GPU_TS` | `1` | `134217728` | `0.000000` | `1.908125` | `140.680225` | `0.000000` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_triad` | `GPU_TS` | `1` | `134217728` | `0.166667` | `2.704500` | `148.882671` | `24.813778` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `512` | `85.333333` | `0.061875` | `50.840044` | `4338.350419` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `1024` | `170.666667` | `0.447375` | `28.126095` | `4800.186960` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `2048` | `341.333333` | `3.525542` | `14.276288` | `4872.972963` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `4096` | `682.666667` | `32.503167` | `6.194061` | `4228.478870` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp32_fma_peak` | `GPU_TS` | `1` | `4096` | `4194304.000000` | `18.124125` | `0.000904` | `3791.602450` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp16_fma_peak` | `GPU_TS` | `1` | `4096` | `8388608.000000` | `9.363333` | `0.000875` | `7339.210761` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `512` | `170.666667` | `0.017292` | `90.960831` | `15523.981905` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `1024` | `341.333333` | `0.114333` | `55.027318` | `18782.657822` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `2048` | `682.666667` | `0.853125` | `29.498402` | `20137.575460` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `4096` | `1365.333333` | `7.346292` | `13.702600` | `18708.616471` | `N/A` | `N/A` |

## 7. 미검증 / 한계 항목

- 실제 클러스터 거주율, 클럭 주파수(MHz), 소비 전력(mW)은 `sudo powermetrics` 미실행으로 **미측정(`N/A`)**이다.
- STREAM 대역폭은 명목 트래픽 기준이며 Write-Allocate 및 SLC 적중률 보정이 포함되지 않았다.
- 장시간 열 스로틀링 곡선 및 다중 프로세스 재시작 간 분산(CV)은 별도 반복 실험 전까지 미검증이다.
