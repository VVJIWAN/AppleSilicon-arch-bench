# `m6-arch-bench` 분석 요약 (`clean_r2`)

> **증거 구분 원칙**: 본 보고서는 실측 수치(CSV/JSON)와 캐시·처리량 지문 기반 **추론**을 분리한다. `sudo powermetrics` 미실행 시 주파수/전력/클러스터 거주율은 `N/A`로 유지한다.

## 1. 실행 환경 및 위생 메타데이터

- **SoC / OS**: `Apple M6` / macOS `27.3.1`
- **Topology**: `hw.ncpu=12`, `hw.nperflevels=3`, `cacheline=128B`, `tbfreq=24000000Hz` (`numer/denom=125/3`)
- **Run ID / Mode / Timestamp**: `roofline_cpu_full_20261225T133307Z` / `full` / `2026-12-25T13:33:07Z`
- **Git**: `commit=ad75b93`, `dirty=False`
- **Power**: `ac_power=AC Power`, `low_power_mode=0`
- **Swap (`vm.swapusage`)**: start `0.38 / 1024.00 MB` → end `0.38 / 1024.00 MB`
- **PMU (`freq_mhz` / `power_mw`)**: `N/A` / `N/A`

| Perflevel | Name | Cores | L1I | L1D | L2 | cpusperl2 | sharesl2 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `0` | `Super` | `2` | 192KB | 128KB | 20MB | `2` | `2` |
| `1` | `Performance` | `4` | 128KB | 64KB | 20MB | `4` | `1` |
| `2` | `Efficiency` | `6` | 160KB | 96KB | 8MB | `6` | `N/A` |

## 6. 통일 메모리 Roofline & Accelerate/GPU 피크 (Exp 3A–3B)

- Roofline 플롯: `roofline_clean_r2.png`
- CPU STREAM 최대: `142.60 GB/s` / Metal GPU STREAM 최대: `N/A`
- CPU NEON FP32 피크 (동적 분배, 24-스트림): `992.11 GFLOP/s` / 고정 작업량 (12-스트림, 가장 느린 코어에 묶인 하한): `614.31 GFLOP/s`
- CPU Accelerate MT SGEMM 최대: `2219.66 GFLOP/s` / Parallel SGEMM 최대: `2191.19 GFLOP/s`
- Metal GPU `gpu_fp32_fma_peak`: `N/A` / `gpu_fp16_fma_peak`: `N/A`
- Metal GPU `mps_sgemm` (FP32) 최대: `N/A` / `mps_hgemm` (FP16) 최대: `N/A`

### 6.1 Accelerate (`cblas_sgemm`) 스레딩·계층·병렬 스케일링
| Kernel | Profile/QoS | Threads | N | Time Med (ms) | GFLOP/s Med | GFLOP/s IQR | eff_cpu_threads |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `0.153` | `1750.7` | `1.2` | `1.00` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `0.985` | `2179.4` | `18.1` | `1.95` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `7.740` | `2219.7` | `30.2` | `1.97` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `64.292` | `2137.7` | `11.7` | `1.99` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `1.105` | `1943.9` | `65.5` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `8.743` | `1965.0` | `24.6` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `1.116` | `1924.5` | `10.9` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `9.283` | `1850.7` | `15.0` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `1.128` | `1904.3` | `10.9` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `9.249` | `1857.5` | `16.4` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `1.119` | `1919.8` | `0.9` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `9.249` | `1857.4` | `24.7` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `4.413` | `1946.5` | `14.6` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `13.012` | `1320.3` | `86.6` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `31.831` | `809.6` | `36.5` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `45.494` | `755.3` | `28.3` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `89.646` | `574.9` | `18.6` | `5.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `77.605` | `885.5` | `44.3` | `7.30` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `116.700` | `883.3` | `31.5` | `11.16` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `512` | `4.906` | `1750.8` | `6.0` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `512` | `8.788` | `1954.8` | `103.0` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `512` | `13.367` | `1927.8` | `3.8` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `512` | `17.439` | `1970.2` | `7.8` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `512` | `31.070` | `1658.8` | `111.4` | `5.98` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `512` | `34.698` | `1980.5` | `102.5` | `7.60` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `512` | `55.914` | `1843.5` | `98.0` | `10.06` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `256` | `4.831` | `1736.6` | `9.9` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `256` | `8.890` | `1887.1` | `17.5` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `256` | `13.720` | `1834.2` | `3.2` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `256` | `17.849` | `1879.9` | `3.3` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `256` | `26.810` | `1877.3` | `2.0` | `5.98` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `256` | `30.627` | `2191.2` | `3.7` | `7.35` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `256` | `46.618` | `2159.3` | `26.2` | `10.33` |

### 6.2 전체 Roofline 테이블
| Backend | Kernel | Timer/QoS | Threads | Problem Size | AI (FLOP/B) | Time Med (ms) | BW Med (GB/s) | GFLOP/s Med | freq_mhz | power_mw |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `1` | `134217728` | `0.000000` | `2.296584` | `116.884667` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `2` | `134217728` | `0.000000` | `1.929042` | `139.154801` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `6` | `134217728` | `0.000000` | `1.964333` | `136.654761` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `12` | `134217728` | `0.000000` | `1.966708` | `136.489736` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `1` | `134217728` | `0.125000` | `2.258750` | `118.842482` | `14.855310` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `2` | `134217728` | `0.125000` | `1.882417` | `142.601483` | `17.825185` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `6` | `134217728` | `0.125000` | `1.945792` | `137.956912` | `17.244614` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `12` | `134217728` | `0.125000` | `1.963709` | `136.698185` | `17.087273` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `1` | `134217728` | `0.083333` | `3.068834` | `131.207222` | `10.933935` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `2` | `134217728` | `0.083333` | `2.897833` | `138.949755` | `11.579146` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `6` | `134217728` | `0.083333` | `3.094042` | `130.138241` | `10.844853` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `12` | `134217728` | `0.083333` | `3.046375` | `132.174530` | `11.014544` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `1` | `134217728` | `0.166667` | `3.074291` | `130.974324` | `21.829054` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `2` | `134217728` | `0.166667` | `2.940208` | `136.947177` | `22.824529` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `6` | `134217728` | `0.166667` | `3.166167` | `127.173704` | `21.195617` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `12` | `134217728` | `0.166667` | `3.010833` | `133.734812` | `22.289135` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `1` | `20000000` | `15000000.000000` | `17.498583` | `0.000007` | `109.723170` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `2` | `20000000` | `15000000.000000` | `17.733917` | `0.000014` | `216.534226` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `6` | `20000000` | `15000000.000000` | `24.541333` | `0.000031` | `469.412155` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `12` | `20000000` | `15000000.000000` | `37.505791` | `0.000041` | `614.305135` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `1` | `500` | `15000000.000000` | `15.067459` | `0.000008` | `127.426927` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `2` | `1000` | `15000000.000000` | `15.363584` | `0.000017` | `249.941680` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `6` | `3000` | `15000000.000000` | `19.573875` | `0.000039` | `588.539571` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `12` | `6000` | `15000000.000000` | `23.223250` | `0.000066` | `992.109201` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `256` | `42.666667` | `0.019500` | `40.329846` | `1720.740103` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `512` | `85.333333` | `0.153583` | `20.482267` | `1747.820110` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `1024` | `170.666667` | `1.001000` | `12.570342` | `2145.338310` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `2048` | `341.333333` | `7.730917` | `6.510437` | `2222.229159` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `4096` | `682.666667` | `64.165417` | `3.137618` | `2141.947484` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `85.333333` | `0.153333` | `20.515662` | `1750.669823` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `170.666667` | `0.985333` | `12.770213` | `2179.449636` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `341.333333` | `7.739875` | `6.502902` | `2219.657189` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `682.666667` | `64.292250` | `3.131429` | `2137.721941` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `170.666667` | `1.104708` | `11.390261` | `1943.937808` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `341.333333` | `8.743042` | `5.756766` | `1964.976170` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `170.666667` | `1.115875` | `11.276274` | `1924.484058` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `341.333333` | `9.283125` | `5.421843` | `1850.655807` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `170.666667` | `1.127709` | `11.157942` | `1904.288826` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `341.333333` | `9.248708` | `5.442019` | `1857.542609` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `170.666667` | `1.118625` | `11.248552` | `1919.752954` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `341.333333` | `9.249459` | `5.441578` | `1857.391787` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `170.666667` | `4.413041` | `11.405207` | `1946.488735` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `170.666667` | `13.012417` | `7.735941` | `1320.267340` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `170.666667` | `31.831334` | `4.743595` | `809.573478` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `170.666667` | `45.493834` | `4.425360` | `755.261435` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `170.666667` | `89.646458` | `3.368676` | `574.920735` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `170.666667` | `77.605042` | `5.188493` | `885.502732` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `170.666667` | `116.700292` | `5.175478` | `883.281553` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `512` | `85.333333` | `4.906250` | `20.517360` | `1750.814694` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `512` | `85.333333` | `8.788458` | `22.908068` | `1954.821788` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `512` | `85.333333` | `13.367500` | `22.591351` | `1927.795308` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `512` | `85.333333` | `17.439333` | `23.088795` | `1970.243837` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `512` | `85.333333` | `31.070166` | `19.439219` | `1658.813395` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `512` | `85.333333` | `34.698333` | `23.208791` | `1980.483522` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `512` | `85.333333` | `55.914000` | `21.603884` | `1843.531407` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `256` | `42.666667` | `4.830541` | `40.701031` | `1736.577332` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `256` | `42.666667` | `8.890291` | `44.229823` | `1887.139127` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `256` | `42.666667` | `13.720209` | `42.989433` | `1834.215791` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `256` | `42.666667` | `17.849333` | `44.059461` | `1879.870357` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `256` | `42.666667` | `26.810375` | `43.999683` | `1877.319806` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `256` | `42.666667` | `30.626709` | `51.355959` | `2191.187568` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `256` | `42.666667` | `46.617792` | `50.609347` | `2159.332128` | `N/A` | `N/A` |

## 7. 미검증 / 한계 항목

- 실제 클러스터 거주율, 클럭 주파수(MHz), 소비 전력(mW)은 `sudo powermetrics` 미실행으로 **미측정(`N/A`)**이다.
- STREAM 대역폭은 명목 트래픽 기준이며 Write-Allocate 및 SLC 적중률 보정이 포함되지 않았다.
- 장시간 열 스로틀링 곡선 및 다중 프로세스 재시작 간 분산(CV)은 별도 반복 실험 전까지 미검증이다.
