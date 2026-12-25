# `m6-arch-bench` 재현성(CV%) 및 장시간 열 안정성 분석 (`v3`)

> `sudo powermetrics` 미실행 상태이므로 `freq_mhz` / `power_mw` / 실제 클러스터 거주율은 `N/A`로 유지한다.

## 1. 독립 반복 재현성 (`N=3`: `v3_r1`, `v3_r2`, `v3_r3`)

- 메타데이터 `(git_commit, git_dirty)`: `[('ee503a0', True)]`

| Metric | Unit | v3_r1 | v3_r2 | v3_r3 | Mean | Median | Std | CV (%) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_tiers: dep_fp32_fma (UI 1T)` | `ns_per_op` | 0.653 | 0.653 | 0.655 | 0.654 | 0.653 | 0.001 | **0.18%** |
| `cpu_tiers: dep_int_shiftxor (UI 1T)` | `ns_per_op` | 0.631 | 0.631 | 0.631 | 0.631 | 0.631 | 0.000 | **0.04%** |
| `cpu_tiers: indep_fp32_fma (UI 1T)` | `gflops` | 114.084 | 109.622 | 109.327 | 111.011 | 109.622 | 2.665 | **2.40%** |
| `cpu_tiers: chase_128KB (UI 1T)` | `ns_per_hop` | 1.314 | 1.343 | 1.313 | 1.323 | 1.314 | 0.017 | **1.29%** |
| `cpu_tiers: chase_160KB (UI 1T)` | `ns_per_hop` | 2.425 | 2.469 | 2.436 | 2.443 | 2.436 | 0.023 | **0.94%** |
| `cpu_tiers: chase_16MB (UI 1T)` | `ns_per_hop` | 7.424 | 7.439 | 7.593 | 7.485 | 7.439 | 0.093 | **1.25%** |
| `cpu_tiers: sweep UI T=2` | `total_gflops` | 214.286 | 214.241 | 214.982 | 214.503 | 214.286 | 0.416 | **0.19%** |
| `cpu_tiers: sweep UI T=6` | `total_gflops` | 437.441 | 424.240 | 422.757 | 428.146 | 424.240 | 8.084 | **1.89%** |
| `cpu_tiers: sweep UI T=12` | `total_gflops` | 580.052 | 590.765 | 573.531 | 581.449 | 580.052 | 8.702 | **1.50%** |
| `cpu_tiers: sweep BG T=12` | `total_gflops` | 157.546 | 156.364 | 156.444 | 156.785 | 156.444 | 0.660 | **0.42%** |
| `cpu_tiers: mixed bg_p4_stream chase_16MB` | `ns_per_hop` | 150.262 | 152.254 | 166.458 | 156.325 | 152.254 | 8.832 | **5.65%** |
| `cpu_tiers: mixed bg_e6_stream chase_16MB` | `ns_per_hop` | 8.257 | 8.093 | 16.493 | 10.948 | 8.257 | 4.804 | **43.88%** |
| `roofline_cpu: stream_scale max (128MB)` | `GB/s` | 139.932 | 143.953 | 138.565 | 140.816 | 139.932 | 2.801 | **1.99%** |
| `roofline_cpu: stream_triad max (128MB)` | `GB/s` | 135.009 | 128.498 | 137.436 | 133.648 | 135.009 | 4.622 | **3.46%** |
| `roofline_cpu: neon_fp32_fma_peak (12T)` | `GFLOP/s` | 610.908 | 607.046 | 616.942 | 611.632 | 610.908 | 4.988 | **0.82%** |
| `roofline_cpu: accelerate_sgemm_mt (N=2048)` | `GFLOP/s` | 2231.019 | 2216.400 | 2216.829 | 2221.416 | 2216.829 | 8.319 | **0.37%** |
| `roofline_cpu: accelerate_sgemm_par (T=2)` | `GFLOP/s` | 2278.195 | 2259.085 | 2220.123 | 2252.468 | 2259.085 | 29.596 | **1.31%** |
| `roofline_cpu: accelerate_sgemm_par (T=12)` | `GFLOP/s` | 1428.429 | 1413.027 | 1432.376 | 1424.611 | 1428.429 | 10.224 | **0.72%** |
| `roofline_gpu: gpu_stream_triad (128MB)` | `GB/s` | 145.645 | 148.997 | 149.560 | 148.067 | 148.997 | 2.117 | **1.43%** |
| `roofline_gpu: gpu_fp32_fma_peak` | `GFLOP/s` | 4065.850 | 4029.759 | 3844.876 | 3980.162 | 4029.759 | 118.542 | **2.98%** |
| `roofline_gpu: gpu_fp16_fma_peak` | `GFLOP/s` | 8276.214 | 8276.671 | 7352.822 | 7968.569 | 8276.214 | 533.253 | **6.69%** |
| `roofline_gpu: mps_sgemm FP32 (N=2048)` | `GFLOP/s` | 4872.743 | 4862.686 | 4869.290 | 4868.239 | 4869.290 | 5.110 | **0.10%** |
| `roofline_gpu: mps_hgemm FP16 (N=2048)` | `GFLOP/s` | 20412.736 | 20391.536 | 20122.833 | 20309.035 | 20391.536 | 161.603 | **0.80%** |
| `coexec: solo GPU triad (256MB)` | `GB/s` | 145.251 | 145.172 | 146.202 | 145.542 | 145.251 | 0.573 | **0.39%** |
| `coexec: UI 1T + GPU combined` | `GB/s` | 149.049 | 146.189 | 144.612 | 146.617 | 146.189 | 2.249 | **1.53%** |
| `coexec: UI 6T + GPU combined` | `GB/s` | 148.872 | 148.543 | 146.139 | 147.851 | 148.543 | 1.492 | **1.01%** |
| `coexec: UI 12T + GPU combined` | `GB/s` | 137.882 | 142.443 | 144.142 | 141.489 | 142.443 | 3.237 | **2.29%** |
| `coexec: BG 6T + GPU combined` | `GB/s` | 139.860 | 138.978 | 137.833 | 138.890 | 138.978 | 1.016 | **0.73%** |

- **절차 위반 고지**: PLAN 7.1은 클린 커밋 실행을 요구하지만 위 실행은 `git_dirty=true`였다. 실행 바이너리의 소스를 커밋만으로 특정할 수 없다.
- **무효 지표**: `accelerate_sgemm_par` 행은 BLAS 스레드 설정이 워커에 적용되지 않은 구버전 결과다.

## 2. 장시간 연속 부하 열 안정성 및 SoC 전력 예산 공유 (`thermal_v3`)

- 시계열 플롯: `thermal_sustained_v3.png`

| Phase | Device | Duration (s) | Burst Med (GF/s) | Mid Med (GF/s) | Tail Med (GF/s) | Min / Max | Tail/Burst (%) | Combined/Solo (%) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `cpu_12t_neon_solo` | `CPU 12T` | `60` | 700.2 | 691.3 | 689.7 | 674.8 / 701.5 | 98.5% | N/A |
| `gpu_mps_fp32_solo` | `Metal GPU` | `60` | 4633.9 | 4615.4 | 4679.1 | 4444.4 / 4794.6 | 101.0% | N/A |
| `soc_combined_cpu12t_gpu` | `CPU 12T` | `60` | 618.9 | 558.8 | 602.3 | 517.3 / 648.6 | 97.3% | 87.3% |
| `soc_combined_cpu12t_gpu` | `Metal GPU` | `60` | 4409.3 | 3682.0 | 3552.6 | 3298.8 / 4547.4 | 80.6% | 75.9% |

- Swap (`vm.swapusage`): start `0.38 MB` → end `0.38 MB`
- 참고: `cpu_12t_neon_solo`/`soc_combined`의 CPU 스레드는 레지스터 상주 FMA라 CPU발 메모리 대역폭 경합은 배제된다. 다만 단일 실행·고정 페이즈 순서이고, GPU 제출 스레드가 CPU 12T와 코어를 다투며, 이 구간의 전력·클럭을 재지 않았으므로 저하 원인(열/전력 예산 공유)은 가설이며 미규명이다.

