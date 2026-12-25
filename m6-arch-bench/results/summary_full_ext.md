# `m6-arch-bench` 분석 요약 (`full_ext`)

> **증거 구분 원칙**: 본 보고서는 실측 수치(CSV/JSON)와 캐시·처리량 지문 기반 **추론**을 분리한다. `sudo powermetrics` 미실행 시 주파수/전력/클러스터 거주율은 `N/A`로 유지한다.

## 1. 실행 환경 및 위생 메타데이터

- **SoC / OS**: `Apple M6` / macOS `27.3.1`
- **Topology**: `hw.ncpu=12`, `hw.nperflevels=3`, `cacheline=128B`, `tbfreq=24000000Hz` (`numer/denom=125/3`)
- **Run ID / Mode / Timestamp**: `cpu_tiers_full_20261225T122904Z` / `full` / `2026-12-25T12:29:04Z`
- **Git**: `commit=N/A`, `dirty=N/A`
- **Power**: `ac_power=AC Power`, `low_power_mode=0`
- **Swap (`vm.swapusage`)**: start `0.38 / 1024.00 MB` → end `0.38 / 1024.00 MB`
- **PMU (`freq_mhz` / `power_mw`)**: `N/A` / `N/A`

| Perflevel | Name | Cores | L1I | L1D | L2 | cpusperl2 | sharesl2 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `0` | `Super` | `2` | 192KB | 128KB | 20MB | `2` | `2` |
| `1` | `Performance` | `4` | 128KB | 64KB | 20MB | `4` | `1` |
| `2` | `Efficiency` | `6` | 160KB | 96KB | 8MB | `6` | `N/A` |

## 2. 점유 기반 계층 지문 포착 (`occupancy_tier_probe`, Exp 1F)

- 캐시 계층 곡선 플롯: `cache_tiers_full_ext.png`

### 2.1 연산 지연시간/처리량
| Profile | Probe QoS | dep_fp32 (ns) | dep_int (ns) | indep_fp32 (GF/s) | indep_int64 (Gs/s) |
| --- | --- | --- | --- | --- | --- |
| `occ0_ui` | `USER_INTERACTIVE` | 0.652 (IQR 0.005) | 0.631 (IQR 0.006) | 113.848 (IQR 0.991) | 9.494 (IQR 0.074) |
| `occ2ui_init` | `USER_INITIATED` | 0.707 (IQR 0.035) | 0.670 (IQR 0.006) | 102.308 (IQR 17.956) | 8.931 (IQR 0.228) |
| `occ2ui_def` | `DEFAULT` | 0.730 (IQR 0.064) | 0.669 (IQR 0.003) | 97.394 (IQR 18.869) | 8.947 (IQR 0.362) |
| `occ2ui_bg` | `BACKGROUND` | 0.714 (IQR 0.041) | 0.668 (IQR 0.003) | 107.577 (IQR 7.695) | 8.619 (IQR 0.420) |
| `occ6ui_util` | `UTILITY` | 0.786 (IQR 0.054) | 0.672 (IQR 0.004) | 81.268 (IQR 6.397) | 7.500 (IQR 1.533) |

### 2.2 캐시 경계 지문 (`ns_per_hop`)
| Profile | Inferred Tier (Heuristic) | Evidence | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB | 32MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `occ0_ui` | Super candidate (L1D<=128KB) | base=1.27ns, L1_jump=160KB, L2_jump=20MB | 1.26 | 1.27 | 1.26 | 1.26 | 1.26 | 1.26 | 2.44 | 6.76 | 7.10 | 7.34 | 7.42 | 11.47 | 18.50 | 35.97 |
| `occ2ui_init` | Super candidate (L1D<=128KB) | base=1.34ns, L1_jump=128KB, L2_jump=20MB | 1.34 | 1.34 | 1.61 | 1.81 | 1.41 | 1.98 | 3.52 | 7.28 | 7.62 | 7.79 | 9.33 | 15.94 | 21.52 | 49.03 |
| `occ2ui_def` | Super candidate (L1D<=128KB) | base=1.35ns, L1_jump=160KB, L2_jump=16MB | 1.34 | 1.35 | 1.34 | 1.34 | 1.34 | 1.66 | 3.34 | 7.37 | 7.82 | 9.91 | 17.05 | 39.20 | 22.12 | 39.09 |
| `occ2ui_bg` | Super candidate (L1D<=128KB) | base=1.34ns, L1_jump=160KB, L2_jump=20MB | 1.33 | 1.34 | 1.42 | 1.34 | 1.37 | 1.49 | 2.83 | 7.27 | 7.55 | 7.64 | 9.38 | 16.18 | 21.52 | 36.11 |
| `occ6ui_util` | Efficiency candidate (L1D<=96KB) | base=1.36ns, L1_jump=96KB, L2_jump=16MB | 1.35 | 1.36 | 1.66 | 2.00 | 3.32 | 3.77 | 4.49 | 7.41 | 7.78 | 8.33 | 12.98 | 23.48 | 38.24 | 52.87 |

## 4. 간섭 원인 분해 (`interference_breakdown`, Exp 1G — 전경 `USER_INTERACTIVE` 1T)

| Working Set | bg_none | bg_p4_compute | bg_p4_stream | bg_e6_stream |
| --- | --- | --- | --- | --- |
| `32KB` | 1.26 ns | 1.34 ns (+7.0%) | 1.35 ns (+7.4%) | 1.26 ns (-0.0%) |
| `64KB` | 1.26 ns | 1.39 ns (+10.9%) | 1.39 ns (+10.7%) | 1.26 ns (+0.0%) |
| `80KB` | 1.26 ns | 2.39 ns (+90.6%) | 4.46 ns (+254.6%) | 1.26 ns (+0.1%) |
| `112KB` | 1.26 ns | 1.48 ns (+17.7%) | 2.91 ns (+130.8%) | 1.26 ns (-0.2%) |
| `256KB` | 2.83 ns | 4.33 ns (+52.8%) | 4.69 ns (+65.8%) | 2.89 ns (+1.9%) |
| `4MB` | 6.77 ns | 7.27 ns (+7.5%) | 8.95 ns (+32.2%) | 6.80 ns (+0.4%) |
| `16MB` | 7.44 ns | 11.29 ns (+51.7%) | 166.13 ns (+2132.5%) | 8.05 ns (+8.2%) |
| `32MB` | 35.63 ns | 63.86 ns (+79.2%) | 165.98 ns (+365.9%) | 91.11 ns (+155.7%) |

## 5. CPU ↔ Metal GPU 통일 메모리 동시 경합 (`coexec`, Exp 2A–2C)

### 5.1 동시 Triad 대역폭 (`dual_stream_bw`)
| CPU Workload | CPU QoS | CPU Threads | GPU Workload | CPU BW (GB/s) | GPU BW (GB/s) | Combined BW (GB/s) |
| --- | --- | --- | --- | --- | --- | --- |
| `none` | `N/A` | `0` | `gpu_stream_triad` | N/A | 140.82 (IQR 3.82) | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `none` | 127.60 (IQR 8.55) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `gpu_stream_triad` | 58.89 (IQR 0.71) | 89.47 (IQR 1.23) | 148.51 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `none` | 131.93 (IQR 1.10) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `gpu_stream_triad` | 57.34 (IQR 0.74) | 90.85 (IQR 2.75) | 148.61 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `none` | 130.26 (IQR 1.96) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `gpu_stream_triad` | 146.81 (IQR 4.23) | 121.77 (IQR 0.63) | 268.12 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `none` | 193.39 (IQR 41.16) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `gpu_stream_triad` | 107.45 (IQR 19.86) | 74.26 (IQR 3.36) | 183.18 |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `none` | 26.55 (IQR 2.53) | N/A | N/A |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `gpu_stream_triad` | 20.73 (IQR 0.23) | 122.22 (IQR 3.39) | 141.40 |

### 5.2 GPU 배경 부하 vs 전경 CPU (`gpu_bg_vs_cpu_fg`)
| CPU Victim | Unit | none | gpu_stream_triad | mps_sgemm_fp32 |
| --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.65 | 0.66 (+1.8%) | 0.66 (+1.5%) |
| `indep_fp32_fma` | `gflops` | 109.87 | 108.90 (-0.9%) | 109.18 (-0.6%) |
| `chase_4mb` | `ns_per_hop` | 6.88 | 6.72 (-2.3%) | 6.86 (-0.3%) |
| `chase_16mb` | `ns_per_hop` | 9.98 | 32.08 (+221.5%) | 10.89 (+9.1%) |
| `chase_32mb` | `ns_per_hop` | 34.99 | 122.33 (+249.7%) | 77.42 (+121.3%) |

### 5.3 CPU 메모리 스트리밍 vs GPU `MPSMatrixMultiplication` (`cpu_bg_vs_gpu_gemm`)
| GEMM N | none | cpu_stream_ui_2t | cpu_stream_ui_6t | cpu_stream_bg_6t |
| --- | --- | --- | --- | --- |
| `2048` | 4872.9 GF/s | 3569.8 GF/s (-26.7%) | 3593.8 GF/s (-26.2%) | 4741.6 GF/s (-2.7%) |
| `4096` | 4599.4 GF/s | 2634.6 GF/s (-42.7%) | 4563.0 GF/s (-0.8%) | 4108.3 GF/s (-10.7%) |

## 6. 통일 메모리 Roofline & Accelerate/GPU 피크 (Exp 3A–3B)

- Roofline 플롯: `roofline_full_ext.png`
- CPU STREAM 최대: `139.99 GB/s` / Metal GPU STREAM 최대: `149.21 GB/s`
- CPU NEON FP32 피크 (동적 분배, 24-스트림): `N/A` / 고정 작업량 (12-스트림, 가장 느린 코어에 묶인 하한): `607.62 GFLOP/s`
- CPU Accelerate MT SGEMM 최대: `2173.44 GFLOP/s` / Parallel SGEMM 최대: `N/A`
- Metal GPU `gpu_fp32_fma_peak`: `4279.79 GFLOP/s` / `gpu_fp16_fma_peak`: `7337.38 GFLOP/s`
- Metal GPU `mps_sgemm` (FP32) 최대: `4870.10 GFLOP/s` / `mps_hgemm` (FP16) 최대: `20188.85 GFLOP/s`

### 6.1 Accelerate (`cblas_sgemm`) 스레딩·계층·병렬 스케일링

> **무효 행 주의**: 이 실행은 `BLASSetThreading`을 메인 스레드에만 적용해 `accelerate_sgemm_st`/`accelerate_sgemm_parallel`이 실제로는 멀티스레드로 동작했다. `_st`의 원본 `eff_cpu_threads=1.0`은 측정값이 아닌 상수라 `N/A`로 표기한다. 유효한 값은 `roofline_cpu_clean_r1~r3`를 사용한다.

| Kernel | Profile/QoS | Threads | N | Time Med (ms) | GFLOP/s Med | GFLOP/s IQR | eff_cpu_threads |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `0.156` | `1725.8` | `35.0` | `1.00` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `0.994` | `2160.1` | `53.5` | `1.95` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `7.904` | `2173.4` | `36.4` | `1.97` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `63.937` | `2149.6` | `43.1` | `1.99` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `0.980` | `2190.4` | `5.4` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `7.637` | `2249.5` | `2.2` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `0.989` | `2170.5` | `4.6` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `7.766` | `2212.3` | `4.9` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `1.137` | `1889.5` | `3.8` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `9.762` | `1759.8` | `16.7` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `0.977` | `2197.1` | `852.2` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `14.424` | `1191.1` | `666.8` | `N/A` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `3.986` | `2155.0` | `36.6` | `1.94` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `7.790` | `2205.5` | `52.7` | `3.27` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `12.803` | `2012.8` | `128.8` | `4.21` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `17.925` | `1916.9` | `66.2` | `5.29` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `29.662` | `1737.6` | `153.4` | `7.52` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `45.034` | `1525.9` | `105.4` | `9.49` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `74.562` | `1382.5` | `49.0` | `11.08` |

### 6.2 전체 Roofline 테이블
| Backend | Kernel | Timer/QoS | Threads | Problem Size | AI (FLOP/B) | Time Med (ms) | BW Med (GB/s) | GFLOP/s Med | freq_mhz | power_mw |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `1` | `134217728` | `0.000000` | `2.318625` | `115.773554` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `2` | `134217728` | `0.000000` | `1.966875` | `136.478147` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `6` | `134217728` | `0.000000` | `1.999334` | `134.262437` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `12` | `134217728` | `0.000000` | `1.978000` | `135.710544` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `1` | `134217728` | `0.125000` | `2.288916` | `117.276237` | `14.659530` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `2` | `134217728` | `0.125000` | `1.917500` | `139.992415` | `17.499052` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `6` | `134217728` | `0.125000` | `1.940375` | `138.342050` | `17.292756` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `12` | `134217728` | `0.125000` | `1.983875` | `135.308654` | `16.913582` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `1` | `134217728` | `0.083333` | `3.073208` | `131.020479` | `10.918373` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `2` | `134217728` | `0.083333` | `2.900375` | `138.827974` | `11.568998` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `6` | `134217728` | `0.083333` | `3.086833` | `130.442166` | `10.870181` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `12` | `134217728` | `0.083333` | `3.048542` | `132.080576` | `11.006715` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `1` | `134217728` | `0.166667` | `3.058584` | `131.646927` | `21.941154` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `2` | `134217728` | `0.166667` | `2.914292` | `138.165010` | `23.027502` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `6` | `134217728` | `0.166667` | `3.071875` | `131.077334` | `21.846222` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `12` | `134217728` | `0.166667` | `3.073583` | `131.004493` | `21.834082` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `1` | `20000000` | `15000000.000000` | `17.428542` | `0.000007` | `110.164120` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `2` | `20000000` | `15000000.000000` | `18.033042` | `0.000014` | `212.942442` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `6` | `20000000` | `15000000.000000` | `23.730666` | `0.000032` | `485.447817` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `12` | `20000000` | `15000000.000000` | `37.918417` | `0.000041` | `607.620302` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `256` | `42.666667` | `0.019500` | `40.329846` | `1720.740103` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `512` | `85.333333` | `0.153916` | `20.437953` | `1744.038670` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `1024` | `170.666667` | `0.987375` | `12.743803` | `2174.942294` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `2048` | `341.333333` | `7.679583` | `6.553956` | `2237.083600` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `4096` | `682.666667` | `64.763583` | `3.108639` | `2122.164141` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `85.333333` | `0.155542` | `20.224300` | `1725.806895` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `170.666667` | `0.994167` | `12.656739` | `2160.083415` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `341.333333` | `7.904458` | `6.367501` | `2173.440505` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `682.666667` | `63.936500` | `3.148852` | `2149.616471` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `170.666667` | `0.980416` | `12.834258` | `2190.380051` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `341.333333` | `7.637167` | `6.590356` | `2249.508120` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `170.666667` | `0.989375` | `12.718041` | `2170.545696` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `341.333333` | `7.765625` | `6.481339` | `2212.297038` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `170.666667` | `1.136542` | `11.071225` | `1889.489036` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `341.333333` | `9.762334` | `5.155698` | `1759.811658` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `170.666667` | `0.977416` | `12.873651` | `2197.103023` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `341.333333` | `14.423625` | `3.489528` | `1191.092335` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `170.666667` | `3.986041` | `12.626977` | `2155.004073` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `170.666667` | `7.789500` | `12.922947` | `2205.516296` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `170.666667` | `12.802750` | `11.793946` | `2012.833475` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `170.666667` | `17.924958` | `11.231635` | `1916.865767` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `170.666667` | `29.661542` | `10.181193` | `1737.590296` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `170.666667` | `45.034084` | `8.941076` | `1525.943699` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `170.666667` | `74.562292` | `8.100338` | `1382.457705` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_copy` | `GPU_TS` | `1` | `134217728` | `0.000000` | `1.810500` | `148.265924` | `0.000000` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_triad` | `GPU_TS` | `1` | `134217728` | `0.166667` | `2.698542` | `149.211401` | `24.868567` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `512` | `85.333333` | `0.061792` | `50.908612` | `4344.201581` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `1024` | `170.666667` | `0.446750` | `28.165444` | `4806.902438` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `2048` | `341.333333` | `3.527625` | `14.267857` | `4870.095070` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `4096` | `682.666667` | `28.347708` | `7.102041` | `4848.326781` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp32_fma_peak` | `GPU_TS` | `1` | `4096` | `4194304.000000` | `16.056750` | `0.001020` | `4279.787421` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp16_fma_peak` | `GPU_TS` | `1` | `4096` | `8388608.000000` | `9.365667` | `0.000875` | `7337.382297` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `512` | `170.666667` | `0.017375` | `90.524540` | `15449.521461` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `1024` | `341.333333` | `0.113958` | `55.208389` | `18844.463543` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `2048` | `682.666667` | `0.850958` | `29.573509` | `20188.848657` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `4096` | `1365.333333` | `8.494792` | `11.850002` | `16179.202352` | `N/A` | `N/A` |

## 7. 미검증 / 한계 항목

- 실제 클러스터 거주율, 클럭 주파수(MHz), 소비 전력(mW)은 `sudo powermetrics` 미실행으로 **미측정(`N/A`)**이다.
- STREAM 대역폭은 명목 트래픽 기준이며 Write-Allocate 및 SLC 적중률 보정이 포함되지 않았다.
- 장시간 열 스로틀링 곡선 및 다중 프로세스 재시작 간 분산(CV)은 별도 반복 실험 전까지 미검증이다.
