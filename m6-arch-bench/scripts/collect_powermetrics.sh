#!/usr/bin/env bash
# Optional privileged validation script (run manually in macOS Terminal.app).
# Collects hardware power/frequency/cluster residency via `sudo powermetrics`
# alongside a full m6-arch-bench pass and parses the resulting plist stream.
set -euo pipefail

cd "$(dirname "$0")/.."
TAG="${1:-pm_check}"
PM_OUT="results/${TAG}.plist"
PM_JSON="results/${TAG}_summary.json"

echo "[1/3] Starting sudo powermetrics -> ${PM_OUT}"
sudo -v
sudo powermetrics --samplers cpu_power,gpu_power -i 500 -f plist -o "${PM_OUT}" &
PM_PID=$!
trap 'sudo kill -TERM "${PM_PID}" 2>/dev/null || true' EXIT

sleep 1
echo "[2/3] Running full benchmark suite (tag=${TAG})"
./build/cpu_tiers_bench --full --suite all --out-dir results --tag "${TAG}"
./build/roofline_cpu_bench --full --suite all --out-dir results --tag "${TAG}"
./build/roofline_gpu_bench --full --out-dir results --tag "${TAG}"
./build/coexec_bench --full --out-dir results --tag "${TAG}"
python3 analysis/analyze_results.py --results-dir results --tag "${TAG}" --out-dir results

sleep 1
sudo kill -TERM "${PM_PID}" 2>/dev/null || true
wait "${PM_PID}" 2>/dev/null || true
trap - EXIT

echo "[3/3] Parsing ${PM_OUT} -> ${PM_JSON}"
python3 analysis/parse_powermetrics.py --input "${PM_OUT}" > "${PM_JSON}"
cat "${PM_JSON}"
