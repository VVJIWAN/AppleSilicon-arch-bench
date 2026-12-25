#!/usr/bin/env bash
# PLAN 9: four crossover thermal runs with synchronized powermetrics (about 21 minutes).
# Run from macOS Terminal.app; sudo asks for the password once at the start.
# Only powermetrics and stopping it use sudo. The benchmark itself runs as the normal user.
set -euo pipefail

cd "$(dirname "$0")/.."
PREFIX="${1:-thermx}"
MODE="${2:---full}"
BIN=./build/thermal_sustained_bench

fail() { echo "중단: $*" >&2; exit 1; }

[[ "${MODE}" == "--full" || "${MODE}" == "--smoke" ]] || fail "두 번째 인자는 --full 또는 --smoke 입니다"
compgen -G "results/*${PREFIX}_r[1-4]*" >/dev/null && fail "results/에 ${PREFIX}_r* 파일이 이미 있습니다. 다른 이름을 쓰세요."
if [[ "${MODE}" == "--full" ]]; then
  [[ -z "$(git status --porcelain -uno)" ]] || fail "커밋되지 않은 변경이 있습니다 (PLAN 7.1)"
  pmset -g batt | grep -q "AC Power" || fail "전원 어댑터를 연결하세요"
fi

make -B thermal
sudo -v
PM_PID=""
# powermetrics runs as root, so liveness is checked with ps (kill -0 would fail with EPERM)
stop_pm() {
  if [[ -n "${PM_PID}" ]]; then
    sudo -n kill -TERM "${PM_PID}" 2>/dev/null || true
    wait "${PM_PID}" 2>/dev/null || true
    PM_PID=""
  fi
}
# Keep the sudo ticket alive so stopping powermetrics never blocks on a prompt
( while sudo -n true 2>/dev/null; do sleep 50; done ) &
KEEP_PID=$!
caffeinate -dims -w $$ &
trap 'stop_pm; kill "${KEEP_PID}" 2>/dev/null || true' EXIT

for i in 1 2 3 4; do
  TAG="${PREFIX}_r${i}"
  echo "=== ${TAG} ($(date '+%H:%M:%S')) ==="
  sudo powermetrics --samplers cpu_power,gpu_power,thermal -i 1000 -f plist -o "results/${TAG}.plist" &
  PM_PID=$!
  sleep 2
  ps -p "${PM_PID}" >/dev/null || fail "powermetrics가 시작되지 않았습니다"
  "${BIN}" "${MODE}" --suite "xover${i}" --out-dir results --tag "${TAG}"
  sleep 2
  ps -p "${PM_PID}" >/dev/null || fail "powermetrics가 도중에 멈췄습니다"
  stop_pm
  python3 analysis/analyze_thermal_xover.py --extract "results/${TAG}.plist" "results/thermal_power_${TAG}.csv"
  if [[ "${MODE}" == "--full" && "${i}" != 4 ]]; then
    echo "냉각 20초"
    sleep 20
  fi
done

python3 analysis/analyze_thermal_xover.py --prefix "${PREFIX}" --out "results/thermal_xover_${PREFIX}.md"
echo "완료: results/thermal_xover_${PREFIX}.md"
