# AppleSilicon-arch-bench (`m6-arch-bench`)

Apple M6 (32 GB Unified Memory, macOS 27.3.1)의 **3-계층 비대칭 CPU 토폴로지(`Super` / `Performance` / `Efficiency`)**와 **통일 메모리 Roofline (CPU NEON · Accelerate · Metal GPU)** 특성을 비특권 환경(`sudo` 미사용)에서 정량화하는 마이크로벤치마크 프로젝트입니다.

> **상태**: 초안(`v1`, private draft). `coexec_bench` 멀티스레드 캐시 오염 제거 및 `Performance`(64KB L1D) 단독 지문 분리 개선(`v2`) 진행 예정.

## 하드웨어 토폴로지 (`sysctl` 실측)

| Perflevel | Name | Cores | L1I | L1D | L2 | `cpusperl2` | `sharesl2` |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `0` | `Super` | `2` | 192 KB | **128 KB** | 20 MB | `2` | `2` |
| `1` | `Performance` | `4` | 128 KB | **64 KB** | 20 MB | `4` | `1` |
| `2` | `Efficiency` | `6` | 160 KB | **96 KB** | 8 MB | `6` | `N/A` |

- `hw.ncpu=12`, `hw.nperflevels=3`, `hw.memsize=34359738368` (32 GiB), `hw.cachelinesize=128 B`, `hw.tbfrequency=24 MHz` (`mach_timebase_info=125/3`).
- 핵심 단서: L1D 크기가 성능 계층 순으로 비단조적(`P=64KB < E=96KB < S=128KB`)이며 L2도 `E=8MB` vs `S/P=20MB`로 갈림.

## 빌드 및 실행

```bash
cd m6-arch-bench
make all check_py

# 스모크 테스트 (수 초)
./build/cpu_tiers_bench --smoke --suite all --out-dir results --tag smoke
./build/roofline_cpu_bench --smoke --suite all --out-dir results --tag smoke
./build/roofline_gpu_bench --smoke --out-dir results --tag smoke
./build/coexec_bench --smoke --out-dir results --tag smoke
python3 analysis/analyze_results.py --results-dir results --tag smoke --out-dir results

# 본 실험 (--full)
./build/cpu_tiers_bench --full --suite all --out-dir results --tag full_ext
./build/roofline_cpu_bench --full --suite all --out-dir results --tag full_ext
./build/roofline_gpu_bench --full --out-dir results --tag full_ext
./build/coexec_bench --full --out-dir results --tag full_ext
python3 analysis/analyze_results.py --results-dir results --tag full_ext --out-dir results
```

- 오프라인 Metal 셰이더 컴파일러(`xcrun metal`) 없이 CommandLineTools만으로 빌드 가능하도록 MSL 커널을 런타임(`newLibraryWithSource:`)에서 컴파일합니다.

## 초안 주요 실측 결과 (`full` / `full_ext`)

- 상세 설계 및 한계: [m6-arch-bench/PLAN.md](m6-arch-bench/PLAN.md)
- 분석 요약: [summary_full.md](m6-arch-bench/results/summary_full.md), [summary_full_ext.md](m6-arch-bench/results/summary_full_ext.md)

![Apple M6 Unified Memory Roofline](m6-arch-bench/results/roofline_full_ext.png)

![Apple M6 Cache Hierarchy Fingerprint](m6-arch-bench/results/cache_tiers_full_ext.png)

### 핵심 관측 요약
- **통일 메모리 Roofline (128 MB/배열)**: CPU STREAM 최대 `140.0~142.8 GB/s`, Metal GPU STREAM 최대 `149.2~150.7 GB/s`로 동일 DRAM 대역폭 경사선에 수렴.
- **연산 피크**: CPU NEON FP32 (12T) `607.6 GFLOP/s` | Accelerate `cblas_sgemm` `2173.4 GFLOP/s` | Metal GPU FP32 FMA `4279.8 GFLOP/s` | MPS FP32 `4870.1 GFLOP/s` | Metal GPU FP16 FMA `7337.4 GFLOP/s` | MPS FP16 `20188.9 GFLOP/s`.
- **Accelerate 공유 행렬 유닛 병목**: `BLAS_THREADING_SINGLE_THREADED` 동시 실행 스레드 `T=1→12` (`eff_cpu_threads=1.94→11.08`) 확장에도 합산 처리량이 `2155→2206→1382 GFLOP/s`로 포화·감소.
- **QoS 스케줄링 격리**: `BACKGROUND` 6T 스트리밍 하에서 전경 `USER_INTERACTIVE` 변화는 `32KB~4MB`에서 `-0.2% ~ +1.9%`, `16MB` `+8.2%`에 그친 반면 `USER_INITIATED` 4T 스트리밍 하에서는 `80KB` `+254.6%`, `16MB` `+2132.5%`로 급등.

## 알려진 한계 (초안 기준)
- `coexec_bench`의 `dual_stream_bw`에서 `6T/12T` CPU 스트리밍은 4 MB 청크 공용 배열 순회로 인해 L2/SLC 재사용(`268.12 GB/s`)이 혼입됨 (`v2`에서 스레드별 비중첩 256 MB/배열 분할로 수정 예정).
- `occupancy_tier_probe`의 `occ2ui_*`는 측정 중 메모리 할당 시스템콜/마이그레이션으로 순수 `64 KB` P-코어 절벽이 안정적으로 고정되지 않음 (`v2`에서 무할당 6-스레드 동시 배리어로 보완 예정).
- `sudo powermetrics` 미실행 상태이므로 `freq_mhz` / `power_mw` / 실제 클러스터 거주율은 `N/A`(`null`).
- 본 초안 데이터는 GUI 상주 프로세스 환경의 단발 실행이며 `git_commit`은 `null`.
