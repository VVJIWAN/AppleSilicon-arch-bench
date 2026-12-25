# Apple M6 (`Mac18,5`) `powermetrics` 하드웨어 Ground-Truth 검증 (`pm_v3`)

- **샘플 수 / 수집 구간**: `174` samples (약 `87.0 s`)
- **시계열 플롯**: `powermetrics_timeline_pm_v3.png`
- **보안/위생**: 원본 `.plist`는 `.gitignore`로 제외, `kern_bootargs` 미포함.

## 1. 클러스터 및 GPU DVFM / 전력 실측 요약

| Domain | CPU IDs | DVFM Range (MHz) | Avg / Peak Freq (MHz) | Avg / Peak Active | Avg / Peak Power (W) |
| --- | --- | --- | --- | --- | --- |
| `E-Cluster` | `0..5` (6C) | `972 – 2940` | `1558.8 / 2940.0` | `59.9% / 100.0%` | *(전체 CPU 합산 아래 표기)* |
| `PS-Cluster` | `6..11` (6C) | `1440 – 4788` | `4424.6 / 4787.9` | `97.9% / 100.0%` | *(전체 CPU 합산 아래 표기)* |
| `Metal GPU` | `GPU` | `502 – 1735` | `1493.6 / 1735.0` *(활성>10%)* | `12.4% / 100.0%` | `0.89 / 19.50 W` |
| `CPU Total` | `0..11` (12C) | `972 – 4788` | `N/A` | `N/A` | `9.49 / 23.25 W` |
| `ANE` | `ANE` | `N/A` | `N/A` | `N/A` | `0.000 / 0.014 W` |
| **`Combined Package`** | `SoC` | `N/A` | `N/A` | `N/A` | **`10.38 / 26.04 W`** |

## 2. 비특권 추론 vs 하드웨어 Ground-Truth 대조

| 비특권 추론 (No-sudo) | `powermetrics` 실측 검증 결과 | 판정 |
| --- | --- | --- |
| 단일 스레드 `USER_INTERACTIVE` / 유휴 `BACKGROUND`가 상위 2C 계층에 배치 | 다른 PS 코어 활성 `<20%`인 순수 1C 표본 **30건** (`cpu 6`: 22건, `cpu 7`: 8건; 전체 E 유휴 1C 필터 35건: `cpu 6`: 25건, `cpu 7`: 10건), 2C 쌍 (`(6,7)`: 10건), 순수 1C 평균 `3.23 W` @ `4762.9 MHz` | **일치 (단, 표본 경계 전이 제외 기준 명시)** |
| `Super`+`Performance` 6코어와 `Efficiency` 6코어의 상이한 전력·클럭 계층 | `PS-Cluster` (`cpu [6, 7, 8, 9, 10, 11]`, `1440–4788 MHz`) + `E-Cluster` (`cpu [0, 1, 2, 3, 4, 5]`, `972–2940 MHz`) | **신규 구조 확인** |
| 동시 CPU+GPU 실행 시 SoC 패키지 전력 재분배 가능성 | 피크 도메인 합(`CPU 23.25 W + GPU 19.50 W = 42.74 W`) 대비 본 수집 구간 `combined_power` 최댓값은 **`26.04 W`** (관측 하한; `thermal_v3` 구간의 직접 전력 로그는 미수집) | **부분 관측 (상한 단정 불가)** |

## 3. 동시 실행 처리량 대 피크 전력 효율 (피크 전력 상한 기준 보수적 하한 참고치)

> 주: 500 ms 샘플링 주기 특성상 순간 커널(1~3 ms) 단독 평균 전력은 분리되지 않으므로, **측정된 도메인 피크 전력(상한)으로 나눈 보수적 하한 참고치**로 표기한다.

| Workload | Throughput | Peak Domain Power | Ratio (GF/s/W, conservative floor) |
| --- | --- | --- | --- |
| CPU NEON FP32 FMA (12T) | `620.0 GF/s` | `23.25 W` (CPU peak) | `~26.7 GF/s/W` |
| Metal GPU MPS FP32 (`N=2048`) | `4876.7 GF/s` | `19.50 W` (GPU peak) | `~250.1 GF/s/W` |
| Metal GPU MPS FP16 (`N=2048`) | `20462.4 GF/s` | `19.50 W` (GPU peak) | `~1049.4 GF/s/W` |

