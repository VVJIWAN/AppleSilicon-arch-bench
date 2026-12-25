# `m6-arch-bench` 분석 요약 (`clean_r1`)

> **증거 구분 원칙**: 본 보고서는 실측 수치(CSV/JSON)와 캐시·처리량 지문 기반 **추론**을 분리한다. `sudo powermetrics` 미실행 시 주파수/전력/클러스터 거주율은 `N/A`로 유지한다.

## 1. 실행 환경 및 위생 메타데이터

- **SoC / OS**: `Apple M6` / macOS `27.3.1`
- **Topology**: `hw.ncpu=12`, `hw.nperflevels=3`, `cacheline=128B`, `tbfreq=24000000Hz` (`numer/denom=125/3`)
- **Run ID / Mode / Timestamp**: `roofline_cpu_full_20261225T133244Z` / `full` / `2026-12-25T13:32:44Z`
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

- Roofline 플롯: `roofline_clean_r1.png`
- CPU STREAM 최대: `142.85 GB/s` / Metal GPU STREAM 최대: `N/A`
- CPU NEON FP32 피크 (동적 분배, 24-스트림): `994.75 GFLOP/s` / 고정 작업량 (12-스트림, 가장 느린 코어에 묶인 하한): `611.86 GFLOP/s`
- CPU Accelerate MT SGEMM 최대: `2179.45 GFLOP/s` / Parallel SGEMM 최대: `2198.36 GFLOP/s`
- Metal GPU `gpu_fp32_fma_peak`: `N/A` / `gpu_fp16_fma_peak`: `N/A`
- Metal GPU `mps_sgemm` (FP32) 최대: `N/A` / `mps_hgemm` (FP16) 최대: `N/A`

### 6.1 Accelerate (`cblas_sgemm`) 스레딩·계층·병렬 스케일링
| Kernel | Profile/QoS | Threads | N | Time Med (ms) | GFLOP/s Med | GFLOP/s IQR | eff_cpu_threads |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `0.156` | `1719.8` | `7.3` | `1.00` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `0.985` | `2179.4` | `12.9` | `1.95` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `8.436` | `2036.5` | `47.7` | `1.98` |
| `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `69.492` | `1977.8` | `19.8` | `1.95` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `1.099` | `1954.0` | `5.1` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `9.527` | `1803.2` | `32.0` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `1.113` | `1928.9` | `4.9` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `10.248` | `1676.4` | `59.0` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `1.114` | `1928.2` | `8.0` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `10.112` | `1699.0` | `22.5` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `1.111` | `1932.3` | `1.4` | `1.00` |
| `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `10.125` | `1696.8` | `64.3` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `4.408` | `1948.9` | `22.4` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `8.814` | `1949.1` | `96.3` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `22.017` | `1170.4` | `74.4` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `35.653` | `963.7` | `51.9` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `78.766` | `654.3` | `25.6` | `5.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `71.095` | `966.6` | `45.1` | `7.46` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `110.234` | `935.1` | `35.9` | `10.86` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `512` | `4.920` | `1745.9` | `11.0` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `512` | `8.651` | `1985.9` | `53.0` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `512` | `13.339` | `1932.0` | `1.5` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `512` | `17.447` | `1969.4` | `6.0` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `512` | `28.144` | `1831.3` | `67.6` | `5.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `512` | `31.259` | `2198.4` | `56.8` | `7.46` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `512` | `49.957` | `2063.4` | `41.9` | `10.17` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `256` | `4.847` | `1730.5` | `11.0` | `1.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `256` | `8.905` | `1884.1` | `29.6` | `2.00` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `256` | `13.675` | `1840.3` | `1.5` | `2.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `256` | `17.849` | `1879.9` | `3.1` | `3.99` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `256` | `26.819` | `1876.7` | `3.4` | `5.98` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `256` | `30.649` | `2189.6` | `7.4` | `7.48` |
| `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `256` | `46.834` | `2149.4` | `16.9` | `10.12` |

### 6.2 전체 Roofline 테이블
| Backend | Kernel | Timer/QoS | Threads | Problem Size | AI (FLOP/B) | Time Med (ms) | BW Med (GB/s) | GFLOP/s Med | freq_mhz | power_mw |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `1` | `134217728` | `0.000000` | `2.405583` | `111.588524` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `2` | `134217728` | `0.000000` | `1.955167` | `137.295411` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `6` | `134217728` | `0.000000` | `1.956292` | `137.216456` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_copy` | `USER_INTERACTIVE` | `12` | `134217728` | `0.000000` | `2.071333` | `129.595510` | `0.000000` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `1` | `134217728` | `0.125000` | `2.242500` | `119.703659` | `14.962957` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `2` | `134217728` | `0.125000` | `1.879083` | `142.854497` | `17.856812` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `6` | `134217728` | `0.125000` | `1.961584` | `136.846271` | `17.105784` | `N/A` | `N/A` |
| `cpu_neon` | `stream_scale` | `USER_INTERACTIVE` | `12` | `134217728` | `0.125000` | `1.983375` | `135.342765` | `16.917846` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `1` | `134217728` | `0.083333` | `2.992958` | `134.533523` | `11.211127` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `2` | `134217728` | `0.083333` | `2.910583` | `138.341076` | `11.528423` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `6` | `134217728` | `0.083333` | `3.117125` | `129.174539` | `10.764545` | `N/A` | `N/A` |
| `cpu_neon` | `stream_add` | `USER_INTERACTIVE` | `12` | `134217728` | `0.083333` | `3.079375` | `130.758087` | `10.896507` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `1` | `134217728` | `0.166667` | `2.989708` | `134.679769` | `22.446628` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `2` | `134217728` | `0.166667` | `2.920666` | `137.863482` | `22.977247` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `6` | `134217728` | `0.166667` | `3.130792` | `128.610647` | `21.435108` | `N/A` | `N/A` |
| `cpu_neon` | `stream_triad` | `USER_INTERACTIVE` | `12` | `134217728` | `0.166667` | `3.072083` | `131.068459` | `21.844743` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `1` | `20000000` | `15000000.000000` | `16.919458` | `0.000008` | `113.478812` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `2` | `20000000` | `15000000.000000` | `17.759375` | `0.000014` | `216.223825` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `6` | `20000000` | `15000000.000000` | `23.831625` | `0.000032` | `483.391292` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak` | `USER_INTERACTIVE` | `12` | `20000000` | `15000000.000000` | `37.655417` | `0.000041` | `611.864158` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `1` | `500` | `15000000.000000` | `14.549917` | `0.000009` | `131.959516` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `2` | `1000` | `15000000.000000` | `15.368042` | `0.000017` | `249.869177` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `6` | `3000` | `15000000.000000` | `19.583209` | `0.000039` | `588.259054` | `N/A` | `N/A` |
| `cpu_neon` | `neon_fp32_fma_peak_dyn` | `USER_INTERACTIVE` | `12` | `6000` | `15000000.000000` | `23.161708` | `0.000066` | `994.745293` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `256` | `42.666667` | `0.019458` | `40.416898` | `1724.454312` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `512` | `85.333333` | `0.156083` | `20.154200` | `1719.825067` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `1024` | `170.666667` | `1.001250` | `12.567203` | `2144.802645` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `2048` | `341.333333` | `8.359959` | `6.020562` | `2055.018354` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm` | `DEFAULT_ACCEL` | `12` | `4096` | `682.666667` | `69.993417` | `2.876365` | `1963.598283` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `512` | `85.333333` | `0.156084` | `20.154071` | `1719.814049` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `1024` | `170.666667` | `0.985333` | `12.770213` | `2179.449636` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `2048` | `341.333333` | `8.436042` | `5.966263` | `2036.484549` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_mt` | `ACCEL_MT` | `12` | `4096` | `682.666667` | `69.492083` | `2.897116` | `1977.764193` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `1024` | `170.666667` | `1.099000` | `11.449419` | `1954.034257` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC0_UI` | `1` | `2048` | `341.333333` | `9.527208` | `5.282938` | `1803.242795` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `1024` | `170.666667` | `1.113292` | `11.302436` | `1928.949142` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_INIT` | `1` | `2048` | `341.333333` | `10.248209` | `4.911263` | `1676.377715` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `1024` | `170.666667` | `1.113750` | `11.297789` | `1928.155913` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC2_BG` | `1` | `2048` | `341.333333` | `10.111541` | `4.977644` | `1699.035704` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `1024` | `170.666667` | `1.111375` | `11.321932` | `1932.276368` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_st` | `ACCEL_ST_OCC6_UTIL` | `1` | `2048` | `341.333333` | `10.124625` | `4.971211` | `1696.840049` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `1024` | `170.666667` | `4.407542` | `11.419437` | `1948.917240` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `1024` | `170.666667` | `8.814208` | `11.420572` | `1949.110934` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `1024` | `170.666667` | `22.017250` | `6.858029` | `1170.436988` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `1024` | `170.666667` | `35.652833` | `5.646861` | `963.730943` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `1024` | `170.666667` | `78.766334` | `3.833997` | `654.335487` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `1024` | `170.666667` | `71.095417` | `5.663560` | `966.580965` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `1024` | `170.666667` | `110.233500` | `5.479095` | `935.098814` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `512` | `85.333333` | `4.920042` | `20.459845` | `1745.906761` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `512` | `85.333333` | `8.651083` | `23.271837` | `1985.863410` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `512` | `85.333333` | `13.338667` | `22.640185` | `1931.962450` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `512` | `85.333333` | `17.447083` | `23.078539` | `1969.368654` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `512` | `85.333333` | `28.143583` | `21.460657` | `1831.309381` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `512` | `85.333333` | `31.259416` | `25.762041` | `2198.360863` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `512` | `85.333333` | `49.957125` | `24.179925` | `2063.353628` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `1` | `256` | `42.666667` | `4.847458` | `40.558990` | `1730.516902` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `2` | `256` | `42.666667` | `8.904500` | `44.159245` | `1884.127801` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `3` | `256` | `42.666667` | `13.674959` | `43.131683` | `1840.285152` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `4` | `256` | `42.666667` | `17.848917` | `44.060488` | `1879.914171` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `6` | `256` | `42.666667` | `26.819459` | `43.984780` | `1876.683941` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `8` | `256` | `42.666667` | `30.649250` | `51.318189` | `2189.576058` | `N/A` | `N/A` |
| `cpu_accelerate` | `accelerate_sgemm_parallel` | `ACCEL_PAR_UI` | `12` | `256` | `42.666667` | `46.833583` | `50.376158` | `2149.382762` | `N/A` | `N/A` |

## 7. 미검증 / 한계 항목

- 실제 클러스터 거주율, 클럭 주파수(MHz), 소비 전력(mW)은 `sudo powermetrics` 미실행으로 **미측정(`N/A`)**이다.
- STREAM 대역폭은 명목 트래픽 기준이며 Write-Allocate 및 SLC 적중률 보정이 포함되지 않았다.
- 장시간 열 스로틀링 곡선 및 다중 프로세스 재시작 간 분산(CV)은 별도 반복 실험 전까지 미검증이다.
