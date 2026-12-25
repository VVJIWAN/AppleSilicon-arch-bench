# `m6-arch-bench` 분석 요약 (`v3_r1`)

> **증거 구분 원칙**: 본 보고서는 실측 수치(CSV/JSON)와 캐시·처리량 지문 기반 **추론**을 분리한다. `sudo powermetrics` 미실행 시 주파수/전력/클러스터 거주율은 `N/A`로 유지한다.

## 1. 실행 환경 및 위생 메타데이터

- **SoC / OS**: `Apple M6` / macOS `27.3.1`
- **Topology**: `hw.ncpu=12`, `hw.nperflevels=3`, `cacheline=128B`, `tbfreq=24000000Hz` (`numer/denom=125/3`)
- **Run ID / Mode / Timestamp**: `cpu_tiers_full_20261225T125050Z` / `full` / `2026-12-25T12:50:50Z`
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

- 캐시 계층 곡선 플롯: `cache_tiers_v3_r1.png`

### 2.1 연산 지연시간/처리량
| Profile | Probe QoS | dep_fp32 (ns) | dep_int (ns) | indep_fp32 (GF/s) | indep_int64 (Gs/s) |
| --- | --- | --- | --- | --- | --- |
| `occ0_ui` | `USER_INTERACTIVE` | 0.654 (IQR 0.007) | 0.631 (IQR 0.004) | 112.275 (IQR 1.233) | 9.423 (IQR 0.113) |
| `occ2ui_init` | `USER_INITIATED` | 0.707 (IQR 0.043) | 0.668 (IQR 0.001) | 99.994 (IQR 13.370) | 8.337 (IQR 0.693) |
| `occ2ui_def` | `DEFAULT` | 0.744 (IQR 0.036) | 0.672 (IQR 0.005) | 101.813 (IQR 12.504) | 8.718 (IQR 0.255) |
| `occ2ui_bg` | `BACKGROUND` | 0.716 (IQR 0.053) | 0.669 (IQR 0.002) | 106.787 (IQR 10.813) | 8.675 (IQR 0.518) |
| `occ6ui_util` | `UTILITY` | 0.813 (IQR 0.201) | 0.672 (IQR 0.002) | 81.272 (IQR 1.706) | 8.548 (IQR 0.810) |

### 2.2 캐시 경계 지문 (`ns_per_hop`)
| Profile | Inferred Tier (Heuristic) | Evidence | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB | 32MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `occ0_ui` | Super candidate (L1D<=128KB) | base=1.27ns, L1_jump=160KB, L2_jump=20MB | 1.26 | 1.27 | 1.26 | 1.26 | 1.26 | 1.32 | 2.46 | 6.80 | 7.11 | 7.43 | 7.80 | 14.76 | 19.22 | 33.38 |
| `occ2ui_init` | Super candidate (L1D<=128KB) | base=1.36ns, L1_jump=160KB, L2_jump=16MB | 1.34 | 1.36 | 1.38 | 1.39 | 1.40 | 1.43 | 3.20 | 7.24 | 7.65 | 7.81 | 9.78 | 14.96 | 21.78 | 39.40 |
| `occ2ui_def` | Super candidate (L1D<=128KB) | base=1.36ns, L1_jump=160KB, L2_jump=16MB | 1.36 | 1.36 | 1.40 | 1.41 | 1.34 | 1.39 | 3.32 | 7.18 | 7.65 | 8.21 | 10.91 | 16.18 | 21.62 | 51.88 |
| `occ2ui_bg` | Super candidate (L1D<=128KB) | base=1.35ns, L1_jump=160KB, L2_jump=20MB | 1.34 | 1.35 | 1.34 | 1.82 | 1.34 | 1.45 | 3.46 | 7.19 | 7.63 | 7.95 | 9.41 | 16.32 | 20.51 | 38.41 |
| `occ6ui_util` | Ambiguous (non-monotonic: tier migration) | base=1.38ns, L1_jump=80KB, L2_jump=16MB | 1.37 | 1.38 | 2.04 | 1.90 | 2.99 | 2.12 | 3.92 | 7.25 | 7.61 | 8.28 | 12.10 | 16.42 | 19.95 | 62.20 |

### 2.3 동시 6-스레드 무할당 계층 지문 (`parallel_tier_fingerprint`, Exp 1H)

| Thread Label | QoS | indep_fp32 (GF/s) | Inferred Tier | L1/L2 Step | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `par6_bg_t0` | `BACKGROUND` | `110.1` | Super candidate (L1D<=128KB) | base=1.26ns, L1_jump=160KB, L2_jump=20MB | 1.26 | 1.26 | 1.25 | 1.26 | 1.25 | 1.31 | 2.42 | 6.77 | 7.21 | 7.49 | 7.62 | 14.51 | 21.98 |
| `par6_bg_t1` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.35ns, L1_jump=112KB, L2_jump=12MB | 5.35 | 2.81 | 5.31 | 5.65 | 15.54 | 17.64 | 19.55 | 78.45 | 121.81 | 120.37 | 123.62 | 125.76 | 132.96 |
| `par6_bg_t2` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.30ns, L1_jump=112KB, L2_jump=12MB | 5.30 | 2.77 | 5.29 | 5.63 | 15.71 | 18.03 | 18.39 | 44.09 | 120.94 | 120.88 | 123.95 | 126.42 | 129.06 |
| `par6_bg_t3` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.34ns, L1_jump=112KB, L2_jump=12MB | 5.27 | 2.64 | 5.32 | 5.64 | 15.28 | 17.51 | 18.37 | 79.86 | 121.99 | 121.61 | 123.57 | 125.89 | 125.99 |
| `par6_bg_t4` | `BACKGROUND` | `10.6` | Efficiency candidate (L1D<=96KB) | base=5.34ns, L1_jump=112KB, L2_jump=12MB | 5.28 | 2.75 | 5.30 | 5.58 | 15.02 | 17.53 | 17.89 | 76.25 | 121.68 | 119.39 | 123.91 | 126.20 | 124.59 |
| `par6_bg_t5` | `BACKGROUND` | `10.5` | Efficiency candidate (L1D<=96KB) | base=5.29ns, L1_jump=112KB, L2_jump=12MB | 5.27 | 2.74 | 5.33 | 5.62 | 15.25 | 17.93 | 18.10 | 80.41 | 122.59 | 123.58 | 123.94 | 126.30 | 128.90 |
| `par6_ui_t0` | `USER_INTERACTIVE` | `81.2` | Ambiguous (non-monotonic: tier migration) | base=1.39ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.39 | 2.73 | 1.47 | 3.96 | 2.22 | 5.14 | 7.96 | 83.61 | 81.06 | 88.48 | 87.40 | 87.28 |
| `par6_ui_t1` | `USER_INTERACTIVE` | `81.2` | Performance candidate (L1D<=64KB) | base=1.43ns, L1_jump=80KB, L2_jump=12MB | 1.35 | 1.43 | 2.20 | 3.86 | 3.18 | 2.45 | 3.80 | 8.10 | 84.15 | 82.48 | 88.20 | 87.53 | 87.47 |
| `par6_ui_t2` | `USER_INTERACTIVE` | `81.3` | Efficiency candidate (L1D<=96KB) | base=1.43ns, L1_jump=96KB, L2_jump=12MB | 1.34 | 1.43 | 1.64 | 3.72 | 3.84 | 4.62 | 4.38 | 9.12 | 85.41 | 81.80 | 88.31 | 87.22 | 87.22 |
| `par6_ui_t3` | `USER_INTERACTIVE` | `102.0` | Ambiguous (non-monotonic: tier migration) | base=1.44ns, L1_jump=80KB, L2_jump=12MB | 1.35 | 1.44 | 3.90 | 2.91 | 1.44 | 1.51 | 4.72 | 7.93 | 84.29 | 81.11 | 88.36 | 87.31 | 87.48 |
| `par6_ui_t4` | `USER_INTERACTIVE` | `85.4` | Ambiguous (non-monotonic: tier migration) | base=1.42ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.42 | 3.39 | 2.83 | 1.41 | 4.09 | 5.48 | 10.84 | 84.30 | 80.73 | 88.20 | 87.53 | 87.32 |
| `par6_ui_t5` | `USER_INTERACTIVE` | `99.5` | Ambiguous (non-monotonic: tier migration) | base=1.35ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.35 | 2.69 | 1.61 | 2.33 | 2.86 | 3.33 | 7.92 | 84.28 | 80.93 | 88.21 | 87.64 | 87.21 |

## 3. 단일 스레드 QoS 정규화 비교

| Kernel | Unit | USER_INTERACTIVE | USER_INITIATED | DEFAULT | UTILITY | BACKGROUND |
| --- | --- | --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.653 (IQR 0.011, 1.00x) | 0.652 (IQR 0.007, 1.00x) | 0.651 (IQR 0.009, 1.00x) | 0.653 (IQR 0.005, 1.00x) | 0.662 (IQR 0.005, 1.01x) |
| `dep_int_shiftxor` | `ns_per_op` | 0.631 (IQR 0.006, 1.00x) | 0.630 (IQR 0.003, 1.00x) | 0.662 (IQR 0.005, 1.05x) | 0.631 (IQR 0.007, 1.00x) | 0.630 (IQR 0.002, 1.00x) |
| `indep_fp32_fma` | `gflops` | 114.084 (IQR 0.515, 1.00x) | 113.880 (IQR 2.812, 1.00x) | 113.766 (IQR 2.000, 1.00x) | 113.080 (IQR 1.724, 0.99x) | 114.038 (IQR 2.231, 1.00x) |
| `indep_int64_alu` | `gsteps_per_s` | 9.479 (IQR 0.041, 1.00x) | 9.494 (IQR 0.135, 1.00x) | 9.473 (IQR 0.061, 1.00x) | 9.457 (IQR 0.098, 1.00x) | 9.501 (IQR 0.139, 1.00x) |

## 4. 간섭 원인 분해 (`interference_breakdown`, Exp 1G — 전경 `USER_INTERACTIVE` 1T)

| Working Set | bg_none | bg_p4_compute | bg_p4_stream | bg_e6_stream |
| --- | --- | --- | --- | --- |
| `32KB` | 1.27 ns | 1.34 ns (+5.5%) | 1.35 ns (+5.8%) | 1.25 ns (-1.4%) |
| `64KB` | 1.28 ns | 1.37 ns (+7.3%) | 1.41 ns (+10.1%) | 1.25 ns (-1.7%) |
| `80KB` | 1.26 ns | 3.64 ns (+188.7%) | 2.81 ns (+122.6%) | 1.27 ns (+1.0%) |
| `112KB` | 1.26 ns | 1.36 ns (+8.2%) | 1.61 ns (+28.1%) | 1.39 ns (+10.7%) |
| `256KB` | 2.84 ns | 3.81 ns (+34.2%) | 5.74 ns (+101.9%) | 3.07 ns (+8.1%) |
| `4MB` | 6.81 ns | 7.22 ns (+6.1%) | 9.09 ns (+33.5%) | 6.85 ns (+0.6%) |
| `16MB` | 7.46 ns | 10.02 ns (+34.3%) | 167.65 ns (+2148.9%) | 8.86 ns (+18.9%) |
| `32MB` | 31.29 ns | 37.39 ns (+19.5%) | 165.81 ns (+430.0%) | 90.41 ns (+189.0%) |

## 5. CPU ↔ Metal GPU 통일 메모리 동시 경합 (`coexec`, Exp 2A–2C)

### 5.1 동시 Triad 대역폭 (`dual_stream_bw`)
| CPU Workload | CPU QoS | CPU Threads | GPU Workload | CPU BW (GB/s) | GPU BW (GB/s) | Combined BW (GB/s) |
| --- | --- | --- | --- | --- | --- | --- |
| `none` | `N/A` | `0` | `gpu_stream_triad` | N/A | 145.25 (IQR 5.65) | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `none` | 122.51 (IQR 2.67) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `gpu_stream_triad` | 58.24 (IQR 1.30) | 90.65 (IQR 1.77) | 149.05 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `none` | 135.91 (IQR 3.30) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `gpu_stream_triad` | 58.56 (IQR 0.43) | 89.40 (IQR 2.32) | 147.58 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `none` | 125.98 (IQR 0.77) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `gpu_stream_triad` | 57.23 (IQR 0.73) | 91.83 (IQR 1.35) | 148.87 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `none` | 135.80 (IQR 0.47) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `gpu_stream_triad` | 67.02 (IQR 3.03) | 70.52 (IQR 2.84) | 137.88 |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `none` | 26.47 (IQR 0.60) | N/A | N/A |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `gpu_stream_triad` | 20.03 (IQR 0.51) | 120.18 (IQR 1.20) | 139.86 |

### 5.2 GPU 배경 부하 vs 전경 CPU (`gpu_bg_vs_cpu_fg`)
| CPU Victim | Unit | none | gpu_stream_triad | mps_sgemm_fp32 |
| --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.66 | 0.66 (-0.3%) | 0.66 (+0.1%) |
| `indep_fp32_fma` | `gflops` | 108.92 | 109.17 (+0.2%) | 109.12 (+0.2%) |
| `chase_4mb` | `ns_per_hop` | 6.80 | 6.82 (+0.3%) | 6.76 (-0.6%) |
| `chase_16mb` | `ns_per_hop` | 20.83 | 95.42 (+358.0%) | 37.04 (+77.8%) |
| `chase_32mb` | `ns_per_hop` | 56.29 | 121.15 (+115.2%) | 66.70 (+18.5%) |

### 5.3 CPU 메모리 스트리밍 vs GPU `MPSMatrixMultiplication` (`cpu_bg_vs_gpu_gemm`)
| GEMM N | none | cpu_stream_ui_2t | cpu_stream_ui_6t | cpu_stream_bg_6t |
| --- | --- | --- | --- | --- |
| `2048` | 4873.0 GF/s | 3556.2 GF/s (-27.0%) | 2872.6 GF/s (-41.1%) | 4742.0 GF/s (-2.7%) |
| `4096` | 4684.2 GF/s | 2638.3 GF/s (-43.7%) | 2275.3 GF/s (-51.4%) | 4510.7 GF/s (-3.7%) |

## 6. 통일 메모리 Roofline & Accelerate/GPU 피크 (Exp 3A–3B)

- Roofline 플롯: `roofline_v3_r1.png`
- CPU STREAM 최대: `142.35 GB/s` / Metal GPU STREAM 최대: `145.64 GB/s`
- CPU NEON FP32 피크 (동적 분배, 24-스트림): `N/A` / 고정 작업량 (12-스트림, 가장 느린 코어에 묶인 하한): `610.91 GFLOP/s`
- CPU Accelerate MT SGEMM 최대: `2231.02 GFLOP/s` / Parallel SGEMM 최대: `N/A`
- Metal GPU `gpu_fp32_fma_peak`: `4065.85 GFLOP/s` / `gpu_fp16_fma_peak`: `8276.21 GFLOP/s`
- Metal GPU `mps_sgemm` (FP32) 최대: `4872.74 GFLOP/s` / `mps_hgemm` (FP16) 최대: `20412.74 GFLOP/s`

### 6.1 Accelerate (`cblas_sgemm`) 스레딩·계층·병렬 스케일링

> **무효 행 주의**: 이 실행은 `BLASSetThreading`을 메인 스레드에만 적용해 `accelerate_sgemm_st`/`accelerate_sgemm_parallel`이 실제로는 멀티스레드로 동작했다. `_st`의 원본 `eff_cpu_threads=1.0`은 측정값이 아닌 상수라 `N/A`로 표기한다. 유효한 값은 `roofline_cpu_audit_r1~r3`를 사용한다.

| Kernel | Profile/QoS | Threads | N | Time Med (ms) | GFLOP/s Med | GFLOP/s IQR | eff_cpu_threads |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `0.154` | `1746.9` | `1.7` | `1.00` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `0.993` | `2162.2` | `23.4` | `1.94` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `7.700` | `2231.0` | `23.4` | `1.98` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `64.037` | `2146.3` | `19.9` | `1.98` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `0.985` | `2180.8` | `39.9` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `7.838` | `2191.9` | `39.6` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `0.990` | `2169.2` | `21.6` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `7.980` | `2152.8` | `26.7` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `1.134` | `1893.0` | `14.7` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `9.775` | `1757.6` | `28.7` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `0.987` | `2176.3` | `1035.0` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `10.700` | `1605.6` | `814.1` | `N/A` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `3.953` | `2173.0` | `21.0` | `1.95` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `7.541` | `2278.2` | `29.6` | `3.20` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `12.480` | `2065.0` | `88.4` | `4.02` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `16.435` | `2090.6` | `65.9` | `5.29` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `31.882` | `1616.6` | `129.6` | `7.65` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `47.283` | `1453.4` | `86.1` | `9.43` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `72.163` | `1428.4` | `87.5` | `11.02` |

### 6.2 전체 Roofline 테이블
| Backend | Kernel | Timer/QoS | Threads | Problem Size | AI (FLOP/B) | Time Med (ms) | BW Med (GB/s) | GFLOP/s Med | freq_mhz | power_mw |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `1` | `134217728` | `0.000000` | `2.297833` | `116.821134` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `2` | `134217728` | `0.000000` | `1.885709` | `142.352535` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `6` | `134217728` | `0.000000` | `1.945000` | `138.013088` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `12` | `134217728` | `0.000000` | `1.983000` | `135.368359` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `1` | `134217728` | `0.125000` | `2.284500` | `117.502935` | `14.687867` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `2` | `134217728` | `0.125000` | `1.918334` | `139.931553` | `17.491444` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `6` | `134217728` | `0.125000` | `1.951792` | `137.532819` | `17.191602` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `12` | `134217728` | `0.125000` | `1.995334` | `134.531590` | `16.816449` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `1` | `134217728` | `0.083333` | `3.172000` | `126.939844` | `10.578320` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `2` | `134217728` | `0.083333` | `2.934583` | `137.209676` | `11.434140` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `6` | `134217728` | `0.083333` | `3.128750` | `128.694585` | `10.724549` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `12` | `134217728` | `0.083333` | `3.143625` | `128.085629` | `10.673802` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `1` | `134217728` | `0.166667` | `3.175542` | `126.798255` | `21.133042` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `2` | `134217728` | `0.166667` | `2.982417` | `135.009016` | `22.501503` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `6` | `134217728` | `0.166667` | `3.189208` | `126.254915` | `21.042486` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `12` | `134217728` | `0.166667` | `3.104167` | `129.713763` | `21.618961` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `1` | `20000000` | `15000000.000000` | `17.680500` | `0.000007` | `108.594214` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `2` | `20000000` | `15000000.000000` | `17.759500` | `0.000014` | `216.222304` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `6` | `20000000` | `15000000.000000` | `24.441375` | `0.000031` | `471.331912` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `12` | `20000000` | `15000000.000000` | `37.714375` | `0.000041` | `610.907645` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `256` | `42.666667` | `0.019458` | `40.416898` | `1724.454312` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `512` | `85.333333` | `0.156584` | `20.089715` | `1714.322383` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `1024` | `170.666667` | `0.980375` | `12.834795` | `2190.471654` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `2048` | `341.333333` | `7.852291` | `6.409804` | `2187.879841` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `4096` | `682.666667` | `63.821542` | `3.154524` | `2153.488449` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `85.333333` | `0.153667` | `20.471071` | `1746.864688` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `170.666667` | `0.993208` | `12.668960` | `2162.169101` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `341.333333` | `7.700459` | `6.536188` | `2231.018850` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `682.666667` | `64.036541` | `3.143933` | `2146.258235` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `170.666667` | `0.984709` | `12.778305` | `2180.830731` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `341.333333` | `7.838041` | `6.421458` | `2191.857530` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `170.666667` | `0.990000` | `12.710012` | `2169.175402` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `341.333333` | `7.980167` | `6.307092` | `2152.820760` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `170.666667` | `1.134417` | `11.091964` | `1893.028444` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `341.333333` | `9.774875` | `5.149084` | `1757.553849` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `170.666667` | `0.986750` | `12.751874` | `2176.319886` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `341.333333` | `10.700125` | `4.703837` | `1605.576494` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `170.666667` | `3.953083` | `12.732252` | `2172.970968` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `170.666667` | `7.541000` | `13.348799` | `2278.195091` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `170.666667` | `12.479625` | `12.099317` | `2064.950171` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `170.666667` | `16.435250` | `12.249682` | `2090.612456` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `170.666667` | `31.881625` | `9.472224` | `1616.592867` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `170.666667` | `47.283167` | `8.515783` | `1453.360278` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `170.666667` | `72.162625` | `8.369704` | `1428.429400` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_copy` | `GPU_TS` | `1` | `134217728` | `0.000000` | `1.963667` | `136.701132` | `0.000000` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_triad` | `GPU_TS` | `1` | `134217728` | `0.166667` | `2.764625` | `145.644774` | `24.274129` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `512` | `85.333333` | `0.061750` | `50.942960` | `4347.132572` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `1024` | `170.666667` | `0.446750` | `28.165444` | `4806.902438` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `2048` | `341.333333` | `3.525708` | `14.275613` | `4872.742594` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `4096` | `682.666667` | `32.523708` | `6.190149` | `4225.808203` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp32_fma_peak` | `GPU_TS` | `1` | `4096` | `4194304.000000` | `16.901625` | `0.000969` | `4065.850280` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp16_fma_peak` | `GPU_TS` | `1` | `4096` | `8388608.000000` | `8.303250` | `0.000987` | `8276.214345` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `512` | `170.666667` | `0.017375` | `90.524540` | `15449.521461` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `1024` | `341.333333` | `0.113000` | `55.676601` | `19004.279756` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `2048` | `682.666667` | `0.841625` | `29.901469` | `20412.736156` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `4096` | `1365.333333` | `7.343000` | `13.708742` | `18717.003048` | `N/A` | `N/A` |

## 7. 미검증 / 한계 항목

- 실제 클러스터 거주율, 클럭 주파수(MHz), 소비 전력(mW)은 `sudo powermetrics` 미실행으로 **미측정(`N/A`)**이다.
- STREAM 대역폭은 명목 트래픽 기준이며 Write-Allocate 및 SLC 적중률 보정이 포함되지 않았다.
- 장시간 열 스로틀링 곡선 및 다중 프로세스 재시작 간 분산(CV)은 별도 반복 실험 전까지 미검증이다.
