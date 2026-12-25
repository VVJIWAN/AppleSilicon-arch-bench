# `m6-arch-bench` 분석 요약 (`v3_r2`)

> **증거 구분 원칙**: 본 보고서는 실측 수치(CSV/JSON)와 캐시·처리량 지문 기반 **추론**을 분리한다. `sudo powermetrics` 미실행 시 주파수/전력/클러스터 거주율은 `N/A`로 유지한다.

## 1. 실행 환경 및 위생 메타데이터

- **SoC / OS**: `Apple M6` / macOS `27.3.1`
- **Topology**: `hw.ncpu=12`, `hw.nperflevels=3`, `cacheline=128B`, `tbfreq=24000000Hz` (`numer/denom=125/3`)
- **Run ID / Mode / Timestamp**: `cpu_tiers_full_20261225T125222Z` / `full` / `2026-12-25T12:52:22Z`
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

- 캐시 계층 곡선 플롯: `cache_tiers_v3_r2.png`

### 2.1 연산 지연시간/처리량
| Profile | Probe QoS | dep_fp32 (ns) | dep_int (ns) | indep_fp32 (GF/s) | indep_int64 (Gs/s) |
| --- | --- | --- | --- | --- | --- |
| `occ0_ui` | `USER_INTERACTIVE` | 0.654 (IQR 0.006) | 0.631 (IQR 0.006) | 109.682 (IQR 1.212) | 9.123 (IQR 0.103) |
| `occ2ui_init` | `USER_INITIATED` | 0.716 (IQR 0.038) | 0.669 (IQR 0.004) | 104.667 (IQR 14.676) | 8.661 (IQR 0.372) |
| `occ2ui_def` | `DEFAULT` | 0.746 (IQR 0.058) | 0.672 (IQR 0.005) | 100.422 (IQR 19.083) | 8.576 (IQR 0.756) |
| `occ2ui_bg` | `BACKGROUND` | 0.711 (IQR 0.044) | 0.668 (IQR 0.005) | 103.972 (IQR 14.299) | 8.877 (IQR 0.612) |
| `occ6ui_util` | `UTILITY` | 0.821 (IQR 0.136) | 0.676 (IQR 0.007) | 81.266 (IQR 26.405) | 7.985 (IQR 1.095) |

### 2.2 캐시 경계 지문 (`ns_per_hop`)
| Profile | Inferred Tier (Heuristic) | Evidence | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB | 32MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `occ0_ui` | Super candidate (L1D<=128KB) | base=1.26ns, L1_jump=160KB, L2_jump=20MB | 1.26 | 1.26 | 1.29 | 1.28 | 1.29 | 1.34 | 2.48 | 6.81 | 7.19 | 7.32 | 7.41 | 12.19 | 21.23 | 34.74 |
| `occ2ui_init` | Super candidate (L1D<=128KB) | base=1.35ns, L1_jump=160KB, L2_jump=20MB | 1.34 | 1.35 | 1.39 | 1.40 | 1.41 | 1.44 | 3.08 | 7.21 | 7.50 | 7.82 | 9.63 | 15.75 | 18.38 | 47.10 |
| `occ2ui_def` | Super candidate (L1D<=128KB) | base=1.35ns, L1_jump=128KB, L2_jump=16MB | 1.34 | 1.35 | 1.65 | 1.59 | 1.34 | 2.16 | 3.39 | 7.31 | 7.72 | 8.07 | 10.70 | 15.95 | 18.98 | 38.28 |
| `occ2ui_bg` | Super candidate (L1D<=128KB) | base=1.35ns, L1_jump=160KB, L2_jump=16MB | 1.33 | 1.35 | 1.39 | 1.39 | 1.38 | 1.45 | 3.40 | 7.17 | 7.65 | 7.83 | 9.84 | 15.84 | 20.56 | 37.05 |
| `occ6ui_util` | Ambiguous (non-monotonic: tier migration) | base=1.41ns, L1_jump=80KB, L2_jump=16MB | 1.34 | 1.41 | 2.26 | 1.73 | 3.58 | 1.40 | 3.05 | 7.27 | 7.85 | 8.02 | 11.99 | 16.85 | 35.05 | 50.21 |

### 2.3 동시 6-스레드 무할당 계층 지문 (`parallel_tier_fingerprint`, Exp 1H)

| Thread Label | QoS | indep_fp32 (GF/s) | Inferred Tier | L1/L2 Step | 32KB | 64KB | 80KB | 96KB | 112KB | 128KB | 160KB | 4MB | 8MB | 12MB | 16MB | 20MB | 24MB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `par6_bg_t0` | `BACKGROUND` | `107.9` | Super candidate (L1D<=128KB) | base=1.26ns, L1_jump=160KB, L2_jump=20MB | 1.26 | 1.26 | 1.26 | 1.29 | 1.26 | 1.31 | 2.42 | 6.79 | 7.21 | 7.44 | 8.02 | 12.34 | 22.29 |
| `par6_bg_t1` | `BACKGROUND` | `10.4` | Efficiency candidate (L1D<=96KB) | base=5.30ns, L1_jump=112KB, L2_jump=N/A | 5.28 | 5.30 | 5.26 | 3.55 | 15.39 | 16.82 | 18.53 | 103.06 | 119.02 | 118.49 | 121.21 | 123.83 | 136.75 |
| `par6_bg_t2` | `BACKGROUND` | `10.4` | Efficiency candidate (L1D<=96KB) | base=5.30ns, L1_jump=112KB, L2_jump=16MB | 5.29 | 5.29 | 5.30 | 4.06 | 15.02 | 17.90 | 18.53 | 92.18 | 122.35 | 117.00 | 124.55 | 124.18 | 133.98 |
| `par6_bg_t3` | `BACKGROUND` | `10.4` | Efficiency candidate (L1D<=96KB) | base=5.30ns, L1_jump=112KB, L2_jump=24MB | 5.30 | 5.30 | 5.29 | 3.66 | 15.06 | 18.91 | 18.79 | 93.03 | 119.78 | 118.45 | 122.40 | 124.90 | 133.44 |
| `par6_bg_t4` | `BACKGROUND` | `10.4` | Efficiency candidate (L1D<=96KB) | base=5.28ns, L1_jump=112KB, L2_jump=N/A | 5.26 | 5.28 | 5.26 | 3.58 | 15.60 | 17.26 | 19.26 | 101.32 | 121.14 | 118.34 | 121.29 | 124.04 | 134.37 |
| `par6_bg_t5` | `BACKGROUND` | `10.5` | Efficiency candidate (L1D<=96KB) | base=5.32ns, L1_jump=112KB, L2_jump=24MB | 5.30 | 5.32 | 5.29 | 3.57 | 15.18 | 16.64 | 18.69 | 96.04 | 118.48 | 120.19 | 123.64 | 123.33 | 131.35 |
| `par6_ui_t0` | `USER_INTERACTIVE` | `102.1` | Ambiguous (non-monotonic: tier migration) | base=1.40ns, L1_jump=80KB, L2_jump=12MB | 1.35 | 1.40 | 2.32 | 1.36 | 1.92 | 2.55 | 4.22 | 8.11 | 84.22 | 80.38 | 86.93 | 86.99 | 88.14 |
| `par6_ui_t1` | `USER_INTERACTIVE` | `81.9` | Performance candidate (L1D<=64KB) | base=1.44ns, L1_jump=80KB, L2_jump=12MB | 1.34 | 1.44 | 2.61 | 2.45 | 2.95 | 2.65 | 4.12 | 8.30 | 83.74 | 79.97 | 87.10 | 87.25 | 88.07 |
| `par6_ui_t2` | `USER_INTERACTIVE` | `81.2` | Ambiguous (non-monotonic: tier migration) | base=1.43ns, L1_jump=96KB, L2_jump=12MB | 1.35 | 1.43 | 1.70 | 5.24 | 1.37 | 1.43 | 4.42 | 7.38 | 83.83 | 81.05 | 87.30 | 87.16 | 88.06 |
| `par6_ui_t3` | `USER_INTERACTIVE` | `86.4` | Efficiency candidate (L1D<=96KB) | base=1.42ns, L1_jump=112KB, L2_jump=12MB | 1.35 | 1.42 | 1.83 | 1.77 | 5.17 | 2.23 | 3.73 | 7.37 | 83.98 | 79.60 | 87.00 | 87.10 | 88.07 |
| `par6_ui_t4` | `USER_INTERACTIVE` | `101.3` | Ambiguous (non-monotonic: tier migration) | base=1.43ns, L1_jump=112KB, L2_jump=12MB | 1.34 | 1.43 | 1.45 | 2.04 | 5.42 | 1.57 | 4.30 | 8.05 | 83.88 | 80.16 | 87.00 | 87.23 | 88.37 |
| `par6_ui_t5` | `USER_INTERACTIVE` | `81.3` | Ambiguous (non-monotonic: tier migration) | base=1.42ns, L1_jump=96KB, L2_jump=12MB | 1.36 | 1.42 | 1.93 | 2.46 | 1.86 | 3.88 | 5.25 | 16.73 | 84.01 | 80.85 | 87.02 | 87.26 | 88.43 |

## 3. 단일 스레드 QoS 정규화 비교

| Kernel | Unit | USER_INTERACTIVE | USER_INITIATED | DEFAULT | UTILITY | BACKGROUND |
| --- | --- | --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.653 (IQR 0.004, 1.00x) | 0.653 (IQR 0.005, 1.00x) | 0.661 (IQR 0.008, 1.01x) | 0.661 (IQR 0.004, 1.01x) | 0.651 (IQR 0.007, 1.00x) |
| `dep_int_shiftxor` | `ns_per_op` | 0.631 (IQR 0.004, 1.00x) | 0.638 (IQR 0.005, 1.01x) | 0.640 (IQR 0.003, 1.01x) | 0.639 (IQR 0.004, 1.01x) | 0.634 (IQR 0.006, 1.01x) |
| `indep_fp32_fma` | `gflops` | 109.622 (IQR 0.534, 1.00x) | 108.041 (IQR 1.862, 0.99x) | 108.197 (IQR 1.988, 0.99x) | 108.476 (IQR 2.205, 0.99x) | 109.919 (IQR 1.317, 1.00x) |
| `indep_int64_alu` | `gsteps_per_s` | 9.079 (IQR 0.171, 1.00x) | 9.023 (IQR 0.134, 0.99x) | 8.970 (IQR 0.128, 0.99x) | 9.186 (IQR 0.088, 1.01x) | 9.175 (IQR 0.099, 1.01x) |

## 4. 간섭 원인 분해 (`interference_breakdown`, Exp 1G — 전경 `USER_INTERACTIVE` 1T)

| Working Set | bg_none | bg_p4_compute | bg_p4_stream | bg_e6_stream |
| --- | --- | --- | --- | --- |
| `32KB` | 1.26 ns | 1.34 ns (+6.4%) | 1.34 ns (+6.6%) | 1.26 ns (-0.5%) |
| `64KB` | 1.26 ns | 1.39 ns (+10.6%) | 1.41 ns (+11.8%) | 1.26 ns (-0.0%) |
| `80KB` | 1.27 ns | 4.97 ns (+292.8%) | 1.36 ns (+7.9%) | 1.26 ns (-0.8%) |
| `112KB` | 1.27 ns | 1.42 ns (+11.7%) | 1.59 ns (+25.4%) | 1.26 ns (-0.7%) |
| `256KB` | 2.84 ns | 3.22 ns (+13.4%) | 6.57 ns (+131.4%) | 2.87 ns (+1.1%) |
| `4MB` | 6.79 ns | 7.29 ns (+7.4%) | 8.97 ns (+32.0%) | 6.82 ns (+0.4%) |
| `16MB` | 7.45 ns | 16.70 ns (+124.2%) | 165.78 ns (+2126.1%) | 7.92 ns (+6.3%) |
| `32MB` | 31.19 ns | 62.49 ns (+100.3%) | 166.57 ns (+434.0%) | 71.10 ns (+128.0%) |

## 5. CPU ↔ Metal GPU 통일 메모리 동시 경합 (`coexec`, Exp 2A–2C)

### 5.1 동시 Triad 대역폭 (`dual_stream_bw`)
| CPU Workload | CPU QoS | CPU Threads | GPU Workload | CPU BW (GB/s) | GPU BW (GB/s) | Combined BW (GB/s) |
| --- | --- | --- | --- | --- | --- | --- |
| `none` | `N/A` | `0` | `gpu_stream_triad` | N/A | 145.17 (IQR 5.24) | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `none` | 121.79 (IQR 3.15) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `1` | `gpu_stream_triad` | 56.79 (IQR 1.11) | 89.34 (IQR 3.40) | 146.19 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `none` | 119.14 (IQR 23.72) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `2` | `gpu_stream_triad` | 57.98 (IQR 0.74) | 90.38 (IQR 1.87) | 149.37 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `none` | 130.58 (IQR 1.88) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `6` | `gpu_stream_triad` | 57.58 (IQR 0.45) | 90.96 (IQR 2.11) | 148.54 |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `none` | 128.57 (IQR 6.28) | N/A | N/A |
| `cpu_stream_triad` | `USER_INTERACTIVE` | `12` | `gpu_stream_triad` | 67.02 (IQR 0.68) | 75.27 (IQR 2.13) | 142.44 |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `none` | 26.58 (IQR 0.22) | N/A | N/A |
| `cpu_stream_triad` | `BACKGROUND` | `6` | `gpu_stream_triad` | 20.11 (IQR 0.82) | 118.70 (IQR 0.74) | 138.98 |

### 5.2 GPU 배경 부하 vs 전경 CPU (`gpu_bg_vs_cpu_fg`)
| CPU Victim | Unit | none | gpu_stream_triad | mps_sgemm_fp32 |
| --- | --- | --- | --- | --- |
| `dep_fp32_fma` | `ns_per_op` | 0.65 | 0.66 (+0.9%) | 0.65 (+0.2%) |
| `indep_fp32_fma` | `gflops` | 108.43 | 108.97 (+0.5%) | 109.05 (+0.6%) |
| `chase_4mb` | `ns_per_hop` | 6.67 | 6.84 (+2.6%) | 6.71 (+0.7%) |
| `chase_16mb` | `ns_per_hop` | 17.50 | 41.67 (+138.1%) | 22.17 (+26.7%) |
| `chase_32mb` | `ns_per_hop` | 29.39 | 108.57 (+269.4%) | 60.52 (+105.9%) |

### 5.3 CPU 메모리 스트리밍 vs GPU `MPSMatrixMultiplication` (`cpu_bg_vs_gpu_gemm`)
| GEMM N | none | cpu_stream_ui_2t | cpu_stream_ui_6t | cpu_stream_bg_6t |
| --- | --- | --- | --- | --- |
| `2048` | 4872.2 GF/s | 3565.5 GF/s (-26.8%) | 3579.9 GF/s (-26.5%) | 4747.8 GF/s (-2.6%) |
| `4096` | 4689.6 GF/s | 2584.3 GF/s (-44.9%) | 2651.2 GF/s (-43.5%) | 4614.7 GF/s (-1.6%) |

## 6. 통일 메모리 Roofline & Accelerate/GPU 피크 (Exp 3A–3B)

- Roofline 플롯: `roofline_v3_r2.png`
- CPU STREAM 최대: `143.95 GB/s` / Metal GPU STREAM 최대: `149.00 GB/s`
- CPU NEON FP32 피크 (동적 분배, 24-스트림): `N/A` / 고정 작업량 (12-스트림, 가장 느린 코어에 묶인 하한): `607.05 GFLOP/s`
- CPU Accelerate MT SGEMM 최대: `2216.40 GFLOP/s` / Parallel SGEMM 최대: `N/A`
- Metal GPU `gpu_fp32_fma_peak`: `4029.76 GFLOP/s` / `gpu_fp16_fma_peak`: `8276.67 GFLOP/s`
- Metal GPU `mps_sgemm` (FP32) 최대: `4862.69 GFLOP/s` / `mps_hgemm` (FP16) 최대: `20391.54 GFLOP/s`

### 6.1 Accelerate (`cblas_sgemm`) 스레딩·계층·병렬 스케일링

> **무효 행 주의**: 이 실행은 `BLASSetThreading`을 메인 스레드에만 적용해 `accelerate_sgemm_st`/`accelerate_sgemm_parallel`이 실제로는 멀티스레드로 동작했다. `_st`의 원본 `eff_cpu_threads=1.0`은 측정값이 아닌 상수라 `N/A`로 표기한다. 유효한 값은 `roofline_cpu_audit_r1~r3`를 사용한다.

| Kernel | Profile/QoS | Threads | N | Time Med (ms) | GFLOP/s Med | GFLOP/s IQR | eff_cpu_threads |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `0.153` | `1749.2` | `1.4` | `1.00` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `0.984` | `2182.7` | `23.7` | `1.95` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `7.751` | `2216.4` | `23.6` | `1.98` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `64.989` | `2114.8` | `18.8` | `1.99` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `0.984` | `2183.2` | `34.5` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `7.906` | `2173.1` | `39.9` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `0.991` | `2166.7` | `50.0` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `8.047` | `2135.0` | `31.9` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `1.149` | `1869.8` | `41.3` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `9.730` | `1765.7` | `31.4` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `0.979` | `2194.5` | `767.0` | `N/A` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `11.685` | `1470.2` | `667.4` | `N/A` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `3.953` | `2173.1` | `15.5` | `1.95` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `7.605` | `2259.1` | `40.2` | `3.19` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `12.213` | `2110.0` | `85.9` | `4.26` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `16.627` | `2066.5` | `142.1` | `5.34` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `31.716` | `1625.0` | `125.7` | `7.71` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `46.766` | `1469.4` | `127.7` | `9.56` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `72.949` | `1413.0` | `48.3` | `10.98` |

### 6.2 전체 Roofline 테이블
| Backend | Kernel | Timer/QoS | Threads | Problem Size | AI (FLOP/B) | Time Med (ms) | BW Med (GB/s) | GFLOP/s Med | freq_mhz | power_mw |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `1` | `134217728` | `0.000000` | `2.269041` | `118.303484` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `2` | `134217728` | `0.000000` | `1.889291` | `142.082642` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `6` | `134217728` | `0.000000` | `1.942083` | `138.220383` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `12` | `134217728` | `0.000000` | `1.994333` | `134.599115` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `1` | `134217728` | `0.125000` | `2.260291` | `118.761459` | `14.845182` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `2` | `134217728` | `0.125000` | `1.864750` | `143.952517` | `17.994065` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `6` | `134217728` | `0.125000` | `1.945459` | `137.980526` | `17.247566` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `12` | `134217728` | `0.125000` | `2.000875` | `134.159033` | `16.769879` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `1` | `134217728` | `0.083333` | `3.165666` | `127.193830` | `10.599486` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `2` | `134217728` | `0.083333` | `3.136250` | `128.386826` | `10.698902` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `6` | `134217728` | `0.083333` | `3.186417` | `126.365502` | `10.530459` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `12` | `134217728` | `0.083333` | `3.146875` | `127.953345` | `10.662779` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `1` | `134217728` | `0.166667` | `3.254500` | `123.721980` | `20.620330` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `2` | `134217728` | `0.166667` | `3.133542` | `128.497778` | `21.416296` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `6` | `134217728` | `0.166667` | `3.264666` | `123.336716` | `20.556119` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `12` | `134217728` | `0.166667` | `3.139959` | `128.235172` | `21.372529` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `1` | `20000000` | `15000000.000000` | `17.781375` | `0.000007` | `107.978151` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `2` | `20000000` | `15000000.000000` | `18.442458` | `0.000014` | `208.215196` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `6` | `20000000` | `15000000.000000` | `23.849875` | `0.000032` | `483.021399` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `12` | `20000000` | `15000000.000000` | `37.954291` | `0.000040` | `607.045986` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `256` | `42.666667` | `0.019500` | `40.329846` | `1720.740103` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `512` | `85.333333` | `0.153959` | `20.432245` | `1743.551569` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `1024` | `170.666667` | `0.983958` | `12.788058` | `2182.495237` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `2048` | `341.333333` | `7.913917` | `6.359891` | `2170.842730` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `4096` | `682.666667` | `70.751209` | `2.845557` | `1942.566854` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `85.333333` | `0.153459` | `20.498817` | `1749.232407` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `170.666667` | `0.983875` | `12.789137` | `2182.679353` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `341.333333` | `7.751250` | `6.493359` | `2216.399830` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `682.666667` | `64.988542` | `3.097878` | `2114.818232` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `170.666667` | `0.983625` | `12.792387` | `2183.234106` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `341.333333` | `7.905833` | `6.366394` | `2173.062495` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `170.666667` | `0.991125` | `12.695585` | `2166.713228` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `341.333333` | `8.046916` | `6.254775` | `2134.963157` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `170.666667` | `1.148500` | `10.955953` | `1869.815976` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `341.333333` | `9.730042` | `5.172809` | `1765.652110` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `170.666667` | `0.978583` | `12.858298` | `2194.482888` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `341.333333` | `11.685500` | `4.307188` | `1470.186914` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `170.666667` | `3.952875` | `12.732922` | `2173.085309` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `170.666667` | `7.604792` | `13.236824` | `2259.084691` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `170.666667` | `12.213167` | `12.363292` | `2110.001753` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `170.666667` | `16.627250` | `12.108231` | `2066.471507` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `170.666667` | `31.716416` | `9.521564` | `1625.013607` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `170.666667` | `46.766083` | `8.609940` | `1469.429816` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `170.666667` | `72.949209` | `8.279456` | `1413.027180` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_copy` | `GPU_TS` | `1` | `134217728` | `0.000000` | `1.806083` | `148.628499` | `0.000000` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_stream_triad` | `GPU_TS` | `1` | `134217728` | `0.166667` | `2.702417` | `148.997447` | `24.832908` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `512` | `85.333333` | `0.061917` | `50.805835` | `4335.431255` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `1024` | `170.666667` | `0.447667` | `28.107771` | `4797.059540` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `2048` | `341.333333` | `3.533000` | `14.246150` | `4862.685878` | `N/A` | `N/A` |
| `metal_gpu` | `mps_sgemm` | `GPU_TS` | `1` | `4096` | `682.666667` | `32.765000` | `6.144563` | `4194.688036` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp32_fma_peak` | `GPU_TS` | `1` | `4096` | `4194304.000000` | `17.053000` | `0.000961` | `4029.758795` | `N/A` | `N/A` |
| `metal_gpu` | `gpu_fp16_fma_peak` | `GPU_TS` | `1` | `4096` | `8388608.000000` | `8.302792` | `0.000987` | `8276.671205` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `512` | `170.666667` | `0.017458` | `90.092489` | `15375.784719` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `1024` | `341.333333` | `0.114333` | `55.027311` | `18782.655431` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `2048` | `682.666667` | `0.842500` | `29.870414` | `20391.535824` | `N/A` | `N/A` |
| `metal_gpu` | `mps_hgemm` | `GPU_TS` | `1` | `4096` | `1365.333333` | `7.331125` | `13.730948` | `18747.320969` | `N/A` | `N/A` |

## 7. 미검증 / 한계 항목

- 실제 클러스터 거주율, 클럭 주파수(MHz), 소비 전력(mW)은 `sudo powermetrics` 미실행으로 **미측정(`N/A`)**이다.
- STREAM 대역폭은 명목 트래픽 기준이며 Write-Allocate 및 SLC 적중률 보정이 포함되지 않았다.
- 장시간 열 스로틀링 곡선 및 다중 프로세스 재시작 간 분산(CV)은 별도 반복 실험 전까지 미검증이다.
