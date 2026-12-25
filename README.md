# AppleSilicon-arch-bench

Apple M6 Mac mini(`Mac18,5`, 32 GB 통합 메모리, macOS 27.3.1)의 CPU 3계층 구조, 통합 메모리 대역폭, CPU와 GPU의 동시 실행 특성을 측정한 마이크로벤치마크입니다.

## 핵심 결과

1. **CPU와 GPU는 약 150 GB/s의 메모리 대역폭을 나눠 씁니다.** 각자 단독으로 약 145~150 GB/s를 쓰지만, 동시에 돌려도 합계는 142~151 GB/s입니다. 애플 공식 사양 170 GB/s의 84~89%입니다.
2. **CPU를 최대로 쓰면 GPU가 20~24% 느려집니다.** 메모리를 쓰지 않는 CPU 부하인데도 GPU 클럭이 시작 직후 약 1733 MHz에서 60초 뒤 약 1370 MHz로 내려갑니다. GPU만 돌리면 60초 뒤에도 1641~1735 MHz입니다.
3. **큰 행렬곱을 여러 스레드로 돌릴 때, 같은 입력을 쓸 수 있다면 공유하는 편이 훨씬 빠릅니다.** `N=1152~1408`에서 스레드마다 따로 두면 4스레드 합산 처리량이 1스레드의 0.43~0.60배로 급락하고, 공유하면 0.94~0.99배를 유지합니다.
4. **백그라운드 작업은 QoS를 `BACKGROUND`로 낮추면 전경 작업을 거의 방해하지 않습니다.** 16 MB 작업셋의 접근 지연이 `USER_INITIATED` 스트리밍 아래에서는 7.5 ns에서 166 ns로 늘지만, `BACKGROUND`에서는 7.6 ns입니다. 단, 32 MB부터는 보호가 약해집니다.
5. **FP16 행렬곱은 FP32보다 4.2배 빠릅니다.** Metal Performance Shaders 기준 20.5 대 4.87 TFLOP/s입니다.

별도 표시가 없으면 수치는 클린 커밋에서 3회 독립 실행한 결과(`v4_r1~r3`)의 중앙값입니다. 초기 주장에서 바뀐 내용과 무효 데이터는 [CORRECTIONS.md](m6-arch-bench/CORRECTIONS.md)에 있습니다.

## 하드웨어 구성

| 계층 | 코어 | L1D | L2 | 최대 클럭 |
| --- | --- | --- | --- | --- |
| Super (S) | 2 | 128 KB | 20 MB | 4788 MHz (S+P 클러스터) |
| Performance (P) | 4 | 64 KB | 20 MB | 단독 값 미확인 |
| Efficiency (E) | 6 | 96 KB | 8 MB | 2940 MHz |

캐시 크기는 `sysctl`, 클럭은 `powermetrics`가 보고한 값입니다. `powermetrics`는 S와 P를 한 클러스터로 묶어 보고합니다. macOS는 스레드를 특정 코어에 고정할 수 없어, 이 저장소는 서로 다른 L1D 크기를 이용해 스레드가 어느 계층에서 돌았는지 추론합니다.

## 상세 결과

### 1. 대역폭과 연산 피크

![Apple M6 Roofline](m6-arch-bench/results/roofline_v4_r1.png)

| 항목 | CPU | GPU |
| --- | --- | --- |
| 메모리 대역폭 (STREAM 최대) | 144.5 GB/s (사양의 85%) | 150.2 GB/s (사양의 88%) |
| FP32 FMA 커널 | 1000 GFLOP/s (NEON, 12T) | 4341 GFLOP/s (Metal 셰이더) |
| FP32 행렬곱 (`N=2048`) | 2234 GFLOP/s (Accelerate) | 4870 GFLOP/s (MPS) |
| FP16 FMA 커널 | 측정 안 함 | 8280 GFLOP/s (Metal 셰이더) |
| FP16 행렬곱 (`N=2048`) | 측정 안 함 | 20488 GFLOP/s (MPS) |

M6 Mac mini의 메모리 대역폭 사양은 24 GB와 32 GB 모델이 170 GB/s, 16 GB 모델이 153 GB/s입니다([애플 사양](https://www.apple.com/mac-mini/specs/)). 측정값은 프로그램이 실제로 쓸 수 있었던 대역폭이라 사양보다 낮습니다.

MPS 행렬곱이 셰이더 FMA 커널보다 빠르므로, 셰이더 수치를 GPU의 한계로 보면 안 됩니다. 이유는 확인하지 못했습니다.

### 2. CPU와 GPU의 메모리 대역폭 분배

양쪽이 서로 다른 256 MB 배열 3개로 STREAM Triad를 동시에 실행했습니다.

| CPU 부하 | CPU (GB/s) | GPU (GB/s) | 합계 (GB/s) |
| --- | --- | --- | --- |
| 없음 | - | 148.3 | 148.3 |
| `USER_INTERACTIVE` 1T | 59.7 | 90.3 | 150.2 |
| `USER_INTERACTIVE` 2T | 57.4 | 93.1 | 150.9 |
| `USER_INTERACTIVE` 6T | 56.4 | 92.9 | 149.5 |
| `USER_INTERACTIVE` 12T | 67.3 | 76.7 | 143.7 |
| `BACKGROUND` 6T | 20.5 | 121.5 | 142.3 |

- CPU 스레드 하나만 스트리밍해도 GPU 대역폭이 39% 줄어듭니다.
- 연산 위주 작업도 영향을 받습니다. CPU 6T가 스트리밍하면 GPU FP32 행렬곱(`N=2048`)이 4875에서 3577 GFLOP/s로 27% 느려집니다. 같은 부하를 `BACKGROUND`로 돌리면 감소는 1%입니다.
- 합계는 회차별 합의 중앙값이라 두 열의 합과 조금 다를 수 있습니다.

### 3. CPU와 GPU를 함께 최대로 쓸 때

60초 연속 부하를 순서를 바꿔 가며 4회 측정하고 전력을 동시에 기록했습니다. 값은 각 구간 마지막 10초의 4회 최소~최대입니다.

| | GPU 단독 | GPU + CPU 12T | GPU + CPU 11T |
| --- | --- | --- | --- |
| GPU 처리량 (단독 대비) | 1.00 | **0.780~0.800** | **0.807~0.825** |
| GPU 클럭 (MHz) | 1641~1735 | 1368~1377 | 1353~1401 |
| GPU 점유율 | 1.00 | 0.96~0.98 | 0.99~1.00 |
| CPU+GPU+ANE 전력 (W) | 19.4~21.3 | 26.4~26.8 | 24.9~27.4 |

- 로그 분해로 보면 GPU 손실의 81~93%가 클럭 저하 비율과 부합합니다. 클럭을 직접 조작한 실험은 아니므로 인과가 확정된 것은 아닙니다. CPU도 단독의 0.83~0.87배로 느려집니다.
- 나머지는 Metal 기준 GPU 점유율이 떨어진 몫입니다. CPU 스레드를 11개로 줄이면 거의 사라지므로 GPU에 작업을 넣는 스레드가 CPU 자리를 다툰 영향으로 보입니다. 다만 `powermetrics`의 GPU 활성 비율은 0.2~0.7%만 줄어 두 지표가 일치하지 않습니다.
- 전력 효율은 GPU FP32 행렬곱이 234~244 GF/s/W, CPU 12T NEON FMA(12-스트림 커널)가 29~35 GF/s/W입니다. 단독 실행의 처리량을 각각 GPU 전력, CPU 전력만으로 나눈 값이며 DRAM 전력은 포함되지 않습니다.
- **제한:** 이 측정의 CPU 커널은 시작 후 값이 무한대로 포화한 채 계속 돌았습니다. 1스레드 대조에서 처리량은 정상 값일 때와 같았고, 정상 값을 유지하는 커널로 4회 다시 재도 판정은 같았습니다(단독 대비 0.757~0.777). 다만 재측정 때는 다른 배경 작업이 GPU를 쓰고 있어, 저하 폭의 차이가 커널 때문인지는 구분하지 못합니다([PLAN 9.5~9.6](m6-arch-bench/PLAN.md)).

원본: [thermal_xover_thermx.md](m6-arch-bench/results/thermal_xover_thermx.md)

### 4. 다중 스레드 행렬곱(Accelerate `cblas_sgemm`)

스레드마다 독립된 행렬곱을 실행했을 때, 4스레드 합산 처리량이 1스레드의 몇 배인지입니다(3회 최소~최대).

| `N` | 입력 A, B를 따로 둠 | A, B를 공유 |
| --- | --- | --- |
| 512 | 1.13 | 1.13~1.14 |
| 1152 | 0.56~0.60 | 0.96~0.99 |
| 1216 | 0.53~0.57 | 0.94~0.97 |
| 1280 | 0.44~0.46 | 0.96~0.98 |
| 1408 | 0.43~0.44 | 0.96~0.98 |

- **스레드를 늘려도 이득은 최대 1.3배입니다.** 코어마다 독립된 행렬 유닛이 있는 것이 아니라 공유한다는 가설과 맞습니다.
- **급락은 스레드별 입력 행렬이 메모리를 압박한다는 가설의 예측과 맞습니다.** 판정 기준을 먼저 커밋한 뒤 새 데이터로 확인했습니다. 다만 입력을 공유하면 작업셋 크기뿐 아니라 읽기 대역폭 요구, 캐시 세트 경합, TLB가 다루는 페이지 수도 함께 줄어, 무엇이 결정적인지는 구분하지 못합니다.
- **기준은 전체 데이터가 아니라 입력(A+B)의 크기입니다.** 입력을 따로 두면 모든 스레드의 A+B 합이 약 28~32 MB일 때부터 1스레드의 0.9배 아래로 내려갑니다. 공유하면 A+B가 16 MB 이하로 유지되어 전체 데이터가 63 MB여도 0.95~0.97배입니다.
- **2의 거듭제곱 크기는 행 간격(`lda`)을 조금 늘리는 편이 빠릅니다.** 128 B만 늘려도 1스레드 처리량이 `N=512`에서 22~24%, `N=1024`에서 12~14% 올랐습니다.

원본: [확증 실험](m6-arch-bench/results/sgemm_footprint_fpc.md), [탐색 실험](m6-arch-bench/results/sgemm_footprint_fp.md)

### 5. QoS에 따른 간섭

`USER_INTERACTIVE` 스레드 하나의 메모리 접근 지연(ns)입니다. 배경에서는 다른 스레드들이 메모리를 스트리밍합니다.

| 작업셋 | 배경 없음 | `BACKGROUND` 6T | `USER_INITIATED` 4T |
| --- | --- | --- | --- |
| 32 KB | 1.26 | 1.25 | 1.34 |
| 4 MB | 6.73 | 6.78 | 8.72 |
| 16 MB | 7.45 | 7.64 | **165.7** |
| 32 MB | 33.4 | 48.3 | **165.2** |

32 MB에서 `BACKGROUND`의 영향은 실행마다 크게 달랐습니다. 이전 측정까지 합친 9회에서 모두 늘었지만 폭은 3~189%였으므로 배율은 인용하지 마세요.

### 6. 스레드 배치 추론과 검증

`BACKGROUND` 스레드 6개를 동시에 돌리면 1개는 S 코어(약 110 GFLOP/s, 128 KB를 넘을 때 지연 급등), 5개는 E 코어(약 10.6 GFLOP/s, 96 KB를 넘을 때 급등)의 특성을 보입니다. 같은 실험을 `powermetrics`와 함께 돌렸을 때도 S 코어 합계 약 1개, E 코어 합계 약 5개가 활성으로 나와 추론과 맞았습니다([지연 곡선](m6-arch-bench/results/cache_tiers_v4_r1.png), [검증 보고서](m6-arch-bench/results/powermetrics_validation_pm_v3.md)).

`USER_INTERACTIVE` 스레드 6개는 측정 중 S와 P 사이를 옮겨 다니는 것으로 보여 대부분 판정할 수 없습니다.

## 재현성

벤치 4종을 3회 반복했을 때의 변동계수(CV)입니다. 전체 28개 지표는 [reproducibility_and_thermal_v4.md](m6-arch-bench/results/reproducibility_and_thermal_v4.md)에 있습니다.

| 지표 | CV |
| --- | --- |
| GPU 연산 (셰이더 FMA, MPS 행렬곱) | 0.02~0.13% |
| CPU+GPU 합산 대역폭 | 0.04~0.44% |
| CPU, GPU 단독 STREAM | 0.06~1.4% |
| CPU 1스레드 연산 | 1.3~2.5% |
| `USER_INTERACTIVE` 6T FMA | 7.2% |
| 12T 동시 행렬곱 (`N=1024`, 입력 분리) | 8.3% |

## 빌드와 실행

Xcode Command Line Tools와 Python 3(`numpy`, `matplotlib`)이 필요합니다.

```bash
cd m6-arch-bench
make all check_py

# 전체 측정 (1회 약 1분 40초). 다른 앱을 닫고 실행하세요.
./build/cpu_tiers_bench    --full --suite all --out-dir results --tag mine
./build/roofline_cpu_bench --full --suite all --out-dir results --tag mine
./build/roofline_gpu_bench --full --out-dir results --tag mine
./build/coexec_bench       --full --out-dir results --tag mine
python3 analysis/analyze_results.py --results-dir results --tag mine

# 행렬곱 급락 실험 (1회 약 30초)
./build/sgemm_footprint_bench --full --suite confirm --out-dir results --tag mine

# CPU+GPU 동시 부하 + 전력 기록 (약 21분, sudo 필요, 커밋되지 않은 변경이 있으면 거부)
./scripts/collect_thermal_xover.sh mine --full
```

## 문서

- [PLAN.md](m6-arch-bench/PLAN.md): 실험 설계, 측정 방법, 사전에 고정한 판정 기준과 결과
- [CORRECTIONS.md](m6-arch-bench/CORRECTIONS.md): 바뀐 주장, 무효 데이터, 실행별 커밋
- [results/](m6-arch-bench/results/): 원본 CSV/JSONL과 자동 생성 보고서

## 한계

- **기기 1대의 결과입니다.** 메모리 대역폭 사양이 다른 16 GB 모델을 포함해 다른 M6 기기나 다른 macOS 버전에서는 확인하지 않았습니다.
- **대역폭은 프로그램이 읽고 쓴 양으로 계산했습니다.** 실제 DRAM 트래픽과 다를 수 있습니다.
- **통제하지 못한 요인이 있습니다.** 스레드를 코어에 고정할 수 없고, 시스템 데몬의 영향도 배제하지 못했습니다.
- **원인을 밝히지 못한 것이 있습니다.**
  - GPU 클럭이 전력 예산 때문에 내려가는지 온도 때문인지 (열 압박 상태는 내내 `Nominal`)
  - 행렬곱 급락이 L2, SLC, DRAM 중 어디서 생기는지
  - 60초 이후의 지속 성능
