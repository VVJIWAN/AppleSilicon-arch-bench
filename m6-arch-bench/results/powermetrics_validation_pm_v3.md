# Apple M6 (`Mac18,5`) `powermetrics` 하드웨어 Ground-Truth 검증 (`pm_v3`)

- **샘플 수 / 수집 구간**: `174` samples (500 ms 간격, 약 `87.0 s`)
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
| 단일 스레드 `USER_INTERACTIVE` / 유휴 `BACKGROUND` 모두 `Super`(2C) 배치 | `PS-Cluster` 단독 1코어 활성(E 유휴) 샘플 **35건 전수**가 `cpu 6`(25건) 및 `cpu 7`(10건)에 집중 (`cpu 8..11`: 각 0건), 2코어 활성도 `(6,7)` 쌍 단독(10건), `PS-Cluster` 평균 `3.60 W` @ `~4.79 GHz` | **일치** |
| `Super`+`Performance` 6코어와 `Efficiency` 6코어의 상이한 전력·클럭 계층 | `powermetrics`가 물리적으로 **6코어 통합 `PS-Cluster` (`cpu 6..11`, `1440–4788 MHz`, 20 DVFM states)** + **6코어 `E-Cluster` (`cpu 0..5`, `972–2940 MHz`, 7 DVFM states)**로 보고함 | **신규 구조 확인** |
| 동시 12T CPU + GPU 부하 시 **SoC 패키지 전력 예산 재분배** (`thermal_v3`: CPU 87.3%, GPU 75.9%) | 피크 **CPU 단독 `23.25 W`**, **GPU 단독 `19.50 W`** 합은 `42.75 W`이나, 동시 실행 시 **`combined_power` 최대 `26.04 W`**로 하드웨어 패키지 전력 상한 존재 | **직접 검증됨** |

## 3. 동시 실행(`pm_v3`) 처리량 대 피크 전력 효율 (상한 기준 참고치)

> 주: 500 ms 샘플링 주기 특성상 순간 커널(1~3 ms) 단독 평균 전력은 분리되지 않으므로, **측정된 피크 전력 대비 비율(보수적 참고치)**로 병기한다.

| Workload | Throughput (`pm_v3`) | Peak Domain Power | Ratio (GF/s/W, ref) |
| --- | --- | --- | --- |
| CPU NEON FP32 FMA (12T) | `620.0 GF/s` | `23.25 W` (CPU peak) | `~26.7 GF/s/W` |
| Metal GPU MPS FP32 (`N=2048`) | `4876.7 GF/s` | `19.50 W` (GPU peak) | `~250.1 GF/s/W` |
| Metal GPU MPS FP16 (`N=2048`) | `20462.4 GF/s` | `19.50 W` (GPU peak) | `~1049.4 GF/s/W` |

