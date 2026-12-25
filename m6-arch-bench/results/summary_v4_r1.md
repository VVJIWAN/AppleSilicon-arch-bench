# `m6-arch-bench` 분석 요약 (`v4_r1`)

> **증거 구분 원칙**: 본 보고서는 실측 수치(CSV/JSON)와 캐시·처리량 지문 기반 **추론**을 분리한다. `sudo powermetrics` 미실행 시 주파수/전력/클러스터 거주율은 `N/A`로 유지한다.

## 1. 실행 환경 및 위생 메타데이터

- **SoC / OS**: `Apple M6` / macOS `27.3.1`
- **Topology**: `hw.ncpu=12`, `hw.nperflevels=3`, `cacheline=128B`, `tbfreq=24000000Hz` (`numer/denom=125/3`)
- **Run ID / Mode / Timestamp**: `cpu_tiers_full_20261225T133530Z` / `full` / `2026-12-25T13:35:30Z`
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

- 캐시 계층 곡선 플롯: `cache_tiers_v4_r1.png`

### 2.1 연산 지연시간/처리량
| Profile | Probe QoS | dep_fp32 (ns) | dep_int (ns) | indep_fp32 (GF/s) | indep_int64 (Gs/s) |
| --- | --- | --- | --- | --- | --- |
| `occ0_ui` | `USER_INTERACTIVE` | 0.651 (IQR 0.002) | 0.629 (IQR 0.002) | 110.132 (IQR 1.149) | 9.331 (IQR 0.269) |
| `occ2ui_init` | `USER_INITIATED` | 0.753 (IQR 0.083) | 0.667 (IQR 0.001) | 105.443 (IQR 20.836) | 8.943 (IQR 0.415) |
| `occ2ui_def` | `DEFAULT` | 0.721 (IQR 0.057) | 0.666 (IQR 0.002) | 107.521 (IQR 8.560) | 8.456 (IQR 0.544) |
| `occ2ui_bg` | `BACKGROUND` | 0.691 (IQR 0.078) | 0.666 (IQR 0.002) | 101.304 (IQR 14.447) | 8.842 (IQR 0.597) |
| `occ6ui_util` | `UTILITY` | 0.793 (IQR 0.066) | 0.672 (IQR 0.003) | 97.080 (IQR 20.707) | 7.989 (IQR 0.990) |

### 2.2 캐시 경계 지문 (`ns_per_hop`)
| Profile | Inferred Tier (Heuristic) | Evidence | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB | 32MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `occ0_ui` | Super candidate (L1D<=128KB) | base=1.26ns, L1_jump=160KB, L2_jump=20MB | 1.26 | 1.26 | 1.26 | 1.26 | 1.26 | 1.30 | 2.42 | 6.66 | 7.18 | 7.33 | 7.50 | 13.06 | 19.11 | 32.34 |
| `occ2ui_init` | Super candidate (L1D<=128KB) | base=1.34ns, L1_jump=160KB, L2_jump=16MB | 1.33 | 1.34 | 1.93 | 1.33 | 1.34 | 1.38 | 2.68 | 7.08 | 7.63 | 7.78 | 9.89 | 16.43 | 20.61 | 35.86 |
| `occ2ui_def` | Super candidate (L1D<=128KB) | base=1.34ns, L1_jump=160KB, L2_jump=20MB | 1.33 | 1.34 | 1.34 | 1.33 | 1.35 | 1.65 | 3.54 | 7.17 | 7.63 | 7.75 | 9.22 | 15.81 | 20.80 | 35.57 |
| `occ2ui_bg` | Ambiguous (non-monotonic: tier migration) | base=1.34ns, L1_jump=96KB, L2_jump=20MB | 1.33 | 1.34 | 1.62 | 2.12 | 1.33 | 2.66 | 3.40 | 7.07 | 7.69 | 7.69 | 8.99 | 15.52 | 22.02 | 39.69 |
| `occ6ui_util` | Super candidate (L1D<=128KB) | base=1.39ns, L1_jump=160KB, L2_jump=16MB | 1.34 | 1.39 | 1.75 | 1.35 | 1.82 | 1.40 | 2.58 | 7.12 | 7.67 | 8.22 | 12.85 | 16.58 | 23.25 | 36.48 |

### 2.3 동시 6-스레드 무할당 계층 지문 (`parallel_tier_fingerprint`, Exp 1H)

| Thread Label | QoS | indep_fp32 (GF/s) | Inferred Tier | L1/L2 Step | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `par6_bg_t0` | `BACKGROUND` | `110.0` | Super candidate (L1D<=128KB) | base=1.25ns, L1_jump=160KB, L2_jump=20MB | 1.25 | 1.25 | 1.25 | 1.25 | 1.25 | 1.30 | 2.41 | 6.70 | 7.01 | 7.39 | 7.62 | 12.08 | 24.20 |
| `par6_bg_t1` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.19ns, L1_jump=112KB, L2_jump=12MB | 5.15 | 5.18 | 5.16 | 5.41 | 12.08 | 16.76 | 16.93 | 93.62 | 130.11 | 143.18 | 159.23 | 131.26 | 138.93 |
| `par6_bg_t2` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.21ns, L1_jump=112KB, L2_jump=12MB | 5.16 | 5.19 | 5.15 | 5.42 | 12.57 | 15.25 | 16.40 | 89.80 | 133.73 | 142.48 | 162.57 | 128.23 | 137.32 |
| `par6_bg_t3` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.22ns, L1_jump=112KB, L2_jump=12MB | 5.13 | 5.22 | 5.16 | 5.44 | 12.46 | 16.35 | 15.98 | 96.66 | 130.25 | 142.36 | 162.56 | 126.52 | 138.25 |
| `par6_bg_t4` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.23ns, L1_jump=112KB, L2_jump=16MB | 5.18 | 5.17 | 5.16 | 5.43 | 12.66 | 16.42 | 15.94 | 106.67 | 133.74 | 143.52 | 159.30 | 131.76 | 140.16 |
| `par6_bg_t5` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.21ns, L1_jump=112KB, L2_jump=12MB | 5.11 | 5.16 | 5.15 | 5.41 | 12.63 | 16.28 | 15.98 | 99.18 | 129.42 | 142.85 | 165.03 | 127.36 | 137.18 |
| `par6_ui_t0` | `USER_INTERACTIVE` | `105.3` | Ambiguous (non-monotonic: tier migration) | base=1.40ns, L1_jump=112KB, L2_jump=12MB | 1.34 | 1.40 | 1.42 | 1.42 | 3.10 | 1.97 | 2.80 | 10.87 | 82.69 | 80.28 | 87.52 | 87.17 | 87.97 |
| `par6_ui_t1` | `USER_INTERACTIVE` | `87.0` | Ambiguous (non-monotonic: tier migration) | base=1.35ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.35 | 2.33 | 1.56 | 3.39 | 5.52 | 4.01 | 9.52 | 81.05 | 79.89 | 87.28 | 87.36 | 87.10 |
| `par6_ui_t2` | `USER_INTERACTIVE` | `88.1` | Ambiguous (non-monotonic: tier migration) | base=1.35ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.35 | 3.07 | 1.76 | 4.48 | 1.38 | 4.51 | 8.53 | 83.24 | 79.76 | 87.28 | 87.29 | 87.21 |
| `par6_ui_t3` | `USER_INTERACTIVE` | `105.7` | Ambiguous (non-monotonic: tier migration) | base=1.35ns, L1_jump=96KB, L2_jump=12MB | 1.34 | 1.35 | 1.34 | 3.76 | 1.83 | 3.85 | 5.11 | 8.68 | 81.80 | 79.51 | 87.20 | 87.38 | 87.18 |
| `par6_ui_t4` | `USER_INTERACTIVE` | `81.3` | Ambiguous (non-monotonic: tier migration) | base=1.34ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.34 | 2.87 | 2.54 | 2.38 | 1.39 | 5.03 | 12.53 | 83.41 | 79.90 | 87.25 | 87.45 | 87.32 |
| `par6_ui_t5` | `USER_INTERACTIVE` | `81.3` | Ambiguous (non-monotonic: tier migration) | base=1.43ns, L1_jump=112KB, L2_jump=12MB | 1.34 | 1.43 | 1.78 | 1.35 | 3.48 | 1.42 | 4.54 | 10.13 | 81.65 | 80.13 | 87.21 | 87.49 | 87.39 |

## 3. 단일 스레드 QoS 정규화 비교

| Kernel | Unit | USER_INTERACTIVE | USER_INITIATED | DEFAULT | UTILITY | BACKGROUND |
| --- | --- | --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.652 (IQR 0.003, 1.00x) | 0.651 (IQR 0.003, 1.00x) | 0.652 (IQR 0.003, 1.00x) | 0.653 (IQR 0.004, 1.00x) | 0.651 (IQR 0.002, 1.00x) |
| `dep_int_shiftxor` | `ns_per_op` | 0.631 (IQR 0.006, 1.00x) | 0.631 (IQR 0.003, 1.00x) | 0.631 (IQR 0.002, 1.00x) | 0.630 (IQR 0.002, 1.00x) | 0.630 (IQR 0.002, 1.00x) |
| `indep_fp32_fma` | `gflops` | 112.178 (IQR 3.635, 1.00x) | 112.119 (IQR 3.086, 1.00x) | 113.416 (IQR 1.761, 1.01x) | 110.186 (IQR 3.006, 0.98x) | 112.165 (IQR 3.291, 1.00x) |
| `indep_int64_alu` | `gsteps_per_s` | 9.456 (IQR 0.091, 1.00x) | 9.490 (IQR 0.101, 1.00x) | 9.485 (IQR 0.107, 1.00x) | 9.501 (IQR 0.071, 1.00x) | 9.485 (IQR 0.088, 1.00x) |

## 4. 간섭 원인 분해 (`interference_breakdown`, Exp 1G — 전경 `USER_INTERACTIVE` 1T)

| Working Set | bg_none | bg_p4_compute | bg_p4_stream | bg_e6_stream |
| --- | --- | --- | --- | --- |
| `32KB` | 1.26 ns | 1.34 ns (+6.9%) | 1.34 ns (+7.1%) | 1.25 ns (-0.1%) |
| `64KB` | 1.26 ns | 1.39 ns (+10.8%) | 1.40 ns (+11.2%) | 1.25 ns (-0.1%) |
| `80KB` | 1.26 ns | 4.98 ns (+296.8%) | 5.80 ns (+361.8%) | 1.25 ns (-0.1%) |
| `112KB` | 1.26 ns | 3.41 ns (+171.2%) | 3.29 ns (+162.0%) | 1.26 ns (-0.1%) |
| `256KB` | 2.82 ns | 6.35 ns (+125.3%) | 6.95 ns (+146.7%) | 2.82 ns (+0.0%) |
| `4MB` | 6.78 ns | 7.25 ns (+6.9%) | 8.72 ns (+28.6%) | 6.78 ns (+0.0%) |
| `16MB` | 7.45 ns | 9.18 ns (+23.2%) | 165.09 ns (+2115.2%) | 7.64 ns (+2.5%) |
| `32MB` | 32.99 ns | 36.41 ns (+10.4%) | 164.23 ns (+397.8%) | 48.34 ns (+46.5%) |

## 5. CPU ↔ Metal GPU 통일 메모리 동시 경합 (`coexec`, Exp 2A–2C)

### 5.1 동시 Triad 대역폭 (`dual_stream_bw`)
| CPU Workload | CPU QoS | CPU Threads | GPU Workload | CPU BW (GB/s) | GPU BW (GB/s) | Combined BW (GB/s) |
| --- | --- | --- | --- | --- | --- | --- |
| `none` | `N/A` | `0` | `gpu_stream_triad` | N/A | 148.29 (IQR 2.31) | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `none` | 130.77 (IQR 1.45) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `gpu_stream_triad` | 60.08 (IQR 1.10) | 90.31 (IQR 0.71) | 150.29 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `none` | 137.94 (IQR 0.98) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `gpu_stream_triad` | 58.23 (IQR 0.82) | 92.89 (IQR 1.29) | 150.93 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `none` | 129.88 (IQR 0.95) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `gpu_stream_triad` | 56.42 (IQR 0.48) | 92.83 (IQR 0.96) | 149.46 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `none` | 133.60 (IQR 1.32) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `gpu_stream_triad` | 65.95 (IQR 2.16) | 78.47 (IQR 2.71) | 144.12 |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `none` | 29.07 (IQR 1.40) | N/A | N/A |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `gpu_stream_triad` | 20.51 (IQR 0.41) | 121.54 (IQR 1.34) | 142.28 |

### 5.2 GPU 배경 부하 vs 전경 CPU (`gpu_bg_vs_cpu_fg`)
| CPU Victim | Unit | none | gpu_stream_triad | mps_sgemm_fp32 |
| --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.65 | 0.65 (-0.3%) | 0.65 (+0.2%) |
| `indep_fp32_fma` | `gflops` | 109.83 | 109.71 (-0.1%) | 109.69 (-0.1%) |
| `chase_4mb` | `ns_per_hop` | 6.79 | 6.69 (-1.5%) | 6.78 (-0.1%) |
| `chase_16mb` | `ns_per_hop` | 7.68 | 8.07 (+5.1%) | 7.84 (+2.1%) |
| `chase_32mb` | `ns_per_hop` | 27.02 | 95.00 (+251.6%) | 53.93 (+99.6%) |

### 5.3 CPU 메모리 스트리밍 vs GPU `MPSMatrixMultiplication` (`cpu_bg_vs_gpu_gemm`)
| GEMM N | none | cpu_stream_ui_2t | cpu_stream_ui_6t | cpu_stream_bg_6t |
| --- | --- | --- | --- | --- |
| `2048` | 4875.1 GF/s | 3530.4 GF/s (-27.6%) | 3576.9 GF/s (-26.6%) | 4823.6 GF/s (-1.1%) |
| `4096` | 4858.9 GF/s | 2666.7 GF/s (-45.1%) | 2748.4 GF/s (-43.4%) | 4672.4 GF/s (-3.8%) |

## 6. 통일 메모리 Roofline & Accelerate/GPU 피크 (Exp 3A–3B)

- Roofline 플롯: `roofline_v4_r1.png`
- CPU STREAM 최대: `145.20 GB/s` / Metal GPU STREAM 최대: `146.52 GB/s`
- CPU NEON FP32 피크 (동적 분배, 24-스트림): `999.54 GFLOP/s` / 고정 작업량 (12-스트림, 가장 느린 코어에 묶인 하한): `614.03 GFLOP/s`
- CPU Accelerate MT SGEMM 최대: `2183.23 GFLOP/s` / Parallel SGEMM 최대: `2189.75 GFLOP/s`
- Metal GPU `gpu_fp32_fma_peak`: `4343.18 GFLOP/s` / `gpu_fp16_fma_peak`: `8279.16 GFLOP/s`
- Metal GPU `mps_sgemm` (FP32) 최대: `4869.17 GFLOP/s` / `mps_hgemm` (FP16) 최대: `20455.27 GFLOP/s`

### 6.1 Accelerate (`cblas_sgemm`) 스레딩·계층·병렬 스케일링
| Kernel | Profile/QoS | Threads | N | Time Med (ms) | GFLOP/s Med | GFLOP/s IQR | eff_cpu_threads |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `0.153` | `1754.0` | `2.1` | `1.00` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `0.984` | `2183.2` | `11.1` | `1.95` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `7.954` | `2160.0` | `39.0` | `1.98` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `65.210` | `2107.6` | `19.4` | `1.99` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `1.101` | `1951.0` | `4.3` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `9.092` | `1889.6` | `28.2` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `1.113` | `1928.9` | `9.4` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `9.541` | `1800.6` | `15.5` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `1.117` | `1923.3` | `9.7` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `9.629` | `1784.1` | `26.5` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `1.113` | `1929.0` | `1.0` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `9.728` | `1766.0` | `20.8` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `4.416` | `1945.0` | `6.6` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `8.673` | `1980.9` | `53.4` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `20.869` | `1234.9` | `209.0` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `44.149` | `778.3` | `37.4` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `85.321` | `604.1` | `50.7` | `5.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `72.953` | `942.0` | `38.1` | `7.53` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `111.845` | `921.6` | `42.5` | `10.82` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `512` | `4.909` | `1749.7` | `9.0` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `512` | `8.795` | `1953.3` | `133.3` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `512` | `13.355` | `1929.6` | `3.6` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `512` | `17.453` | `1968.7` | `10.7` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `512` | `28.444` | `1812.0` | `103.9` | `5.98` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `512` | `32.359` | `2123.7` | `58.6` | `7.51` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `512` | `47.151` | `2186.2` | `24.7` | `10.28` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `256` | `4.826` | `1738.2` | `10.2` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `256` | `8.853` | `1895.0` | `30.8` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `256` | `13.683` | `1839.2` | `4.2` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `256` | `17.821` | `1882.9` | `1.2` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `256` | `26.778` | `1879.6` | `2.9` | `5.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `256` | `30.647` | `2189.8` | `4.2` | `7.41` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `256` | `46.828` | `2149.7` | `21.6` | `10.01` |

### 6.2 전체 Roofline 테이블
| Backend | Kernel | Timer/QoS | Threads | Problem Size | AI (FLOP/B) | Time Med (ms) | BW Med (GB/s) | GFLOP/s Med | freq_mhz | power_mw |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `1` | `134217728` | `0.000000` | `2.299250` | `116.749138` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `2` | `134217728` | `0.000000` | `1.867667` | `143.727686` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `6` | `134217728` | `0.000000` | `1.947417` | `137.841796` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `12` | `134217728` | `0.000000` | `1.994250` | `134.604717` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `1` | `134217728` | `0.125000` | `2.264625` | `118.534175` | `14.816772` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `2` | `134217728` | `0.125000` | `1.848667` | `145.204872` | `18.150609` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `6` | `134217728` | `0.125000` | `1.951583` | `137.547548` | `17.193443` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `12` | `134217728` | `0.125000` | `1.985083` | `135.226313` | `16.903289` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `1` | `134217728` | `0.083333` | `3.109542` | `129.489547` | `10.790796` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `2` | `134217728` | `0.083333` | `2.919584` | `137.914574` | `11.492881` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `6` | `134217728` | `0.083333` | `3.135209` | `128.429455` | `10.702455` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `12` | `134217728` | `0.083333` | `3.061708` | `131.512601` | `10.959383` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `1` | `134217728` | `0.166667` | `3.074709` | `130.956518` | `21.826086` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `2` | `134217728` | `0.166667` | `2.908708` | `138.430253` | `23.071709` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `6` | `134217728` | `0.166667` | `3.122959` | `128.933228` | `21.488871` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `12` | `134217728` | `0.166667` | `3.060750` | `131.553764` | `21.925627` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `1` | `20000000` | `15000000.000000` | `17.511375` | `0.000007` | `109.643018` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `2` | `20000000` | `15000000.000000` | `17.720333` | `0.000014` | `216.700217` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `6` | `20000000` | `15000000.000000` | `25.228375` | `0.000030` | `456.628697` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `12` | `20000000` | `15000000.000000` | `37.522709` | `0.000041` | `614.028161` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `1` | `500` | `15000000.000000` | `14.987167` | `0.000009` | `128.109602` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `2` | `1000` | `15000000.000000` | `15.336625` | `0.000017` | `250.381032` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `6` | `3000` | `15000000.000000` | `19.552541` | `0.000039` | `589.181733` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `12` | `6000` | `15000000.000000` | `23.050542` | `0.000067` | `999.542657` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `256` | `42.666667` | `0.019458` | `40.416898` | `1724.454312` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `512` | `85.333333` | `0.153833` | `20.448980` | `1744.979660` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `1024` | `170.666667` | `1.004417` | `12.527578` | `2138.039926` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `2048` | `341.333333` | `7.868041` | `6.396973` | `2183.500211` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `4096` | `682.666667` | `64.771292` | `3.108269` | `2121.911563` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `85.333333` | `0.153042` | `20.554671` | `1753.998615` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `170.666667` | `0.983625` | `12.792387` | `2183.234106` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `341.333333` | `7.953584` | `6.328172` | `2160.016061` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `682.666667` | `65.209750` | `3.087369` | `2107.644232` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `170.666667` | `1.100709` | `11.431643` | `1951.000353` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `341.333333` | `9.092000` | `5.535817` | `1889.558863` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `170.666667` | `1.113292` | `11.302436` | `1928.949142` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `341.333333` | `9.541417` | `5.275071` | `1800.557421` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `170.666667` | `1.116542` | `11.269538` | `1923.334409` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `341.333333` | `9.629333` | `5.226909` | `1784.118296` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `170.666667` | `1.113250` | `11.302863` | `1929.021916` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `341.333333` | `9.728041` | `5.173873` | `1766.015294` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `170.666667` | `4.416375` | `11.396597` | `1945.019296` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `170.666667` | `8.672958` | `11.606570` | `1980.854650` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `170.666667` | `20.868750` | `7.235457` | `1234.851334` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `170.666667` | `44.149000` | `4.560162` | `778.267647` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `170.666667` | `85.320708` | `3.539468` | `604.069150` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `170.666667` | `72.953125` | `5.519341` | `941.967554` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `170.666667` | `111.845041` | `5.400148` | `921.625261` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `512` | `85.333333` | `4.909250` | `20.504822` | `1749.744786` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `512` | `85.333333` | `8.795084` | `22.890809` | `1953.349074` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `512` | `85.333333` | `13.355125` | `22.612285` | `1929.581623` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `512` | `85.333333` | `17.452917` | `23.070824` | `1968.710352` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `512` | `85.333333` | `28.443958` | `21.234027` | `1811.970316` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `512` | `85.333333` | `32.358625` | `24.886916` | `2123.683461` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `512` | `85.333333` | `47.150750` | `25.619095` | `2186.162789` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `256` | `42.666667` | `4.826000` | `40.739329` | `1738.211355` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `256` | `42.666667` | `8.853458` | `44.413832` | `1894.990183` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `256` | `42.666667` | `13.683208` | `43.105681` | `1839.175725` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `256` | `42.666667` | `17.820917` | `44.129716` | `1882.867868` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `256` | `42.666667` | `26.777833` | `44.053154` | `1879.601236` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `256` | `42.666667` | `30.646792` | `51.322305` | `2189.751671` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `256` | `42.666667` | `46.827625` | `50.382568` | `2149.656234` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_copy` | `GPU_TS` | `1` | `134217728` | `0.000000` | `1.843208` | `145.634896` | `0.000000` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_triad` | `GPU_TS` | `1` | `134217728` | `0.166667` | `2.748125` | `146.519239` | `24.419873` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `512` | `85.333333` | `0.061750` | `50.942960` | `4347.132572` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `1024` | `170.666667` | `0.446792` | `28.162818` | `4806.454207` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `2048` | `341.333333` | `3.528292` | `14.265161` | `4869.174891` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `4096` | `682.666667` | `28.313625` | `7.110590` | `4854.163091` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp32_fma_peak` | `GPU_TS` | `1` | `4096` | `4194304.000000` | `15.822375` | `0.001035` | `4343.183421` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp16_fma_peak` | `GPU_TS` | `1` | `4096` | `8388608.000000` | `8.300292` | `0.000987` | `8279.164095` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `512` | `170.666667` | `0.017333` | `90.742199` | `15486.668682` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `1024` | `341.333333` | `0.114750` | `54.827503` | `18714.454343` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `2048` | `682.666667` | `0.839875` | `29.963773` | `20455.268989` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `4096` | `1365.333333` | `7.321542` | `13.748921` | `18771.859779` | `N/A` | `N/A` |

## 7. 미검증 / 한계 항목

- 실제 클러스터 거주율, 클럭 주파수(MHz), 소비 전력(mW)은 `sudo powermetrics` 미실행으로 **미측정(`N/A`)**이다.
- STREAM 대역폭은 명목 트래픽 기준이며 Write-Allocate 및 SLC 적중률 보정이 포함되지 않았다.
- 장시간 열 스로틀링 곡선 및 다중 프로세스 재시작 간 분산(CV)은 별도 반복 실험 전까지 미검증이다.
