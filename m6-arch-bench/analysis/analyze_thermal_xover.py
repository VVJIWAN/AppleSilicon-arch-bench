#!/usr/bin/env python3
"""Apply the pre-registered PLAN.md section 9 criteria to thermal crossover runs.

--extract converts a raw powermetrics plist into a small CSV (no kern_bootargs), so the
evidence can be committed while the raw plist stays ignored.
"""

from __future__ import annotations

import argparse
import csv
import math
import statistics
from pathlib import Path
from typing import Any

from parse_powermetrics import normalize_to_mhz, parse_plist_stream, parse_ts_epoch

TAIL_SEC = 10
MIN_POWER_SAMPLES = 5
DROP = 0.90        # GPU throughput; stricter than the ~5% instant submission loss seen in smoke
CLOCK_DROP = 0.95
SHARE = 0.5
CONDS = ("cpu12_solo", "gpu_solo", "comb12", "comb11")
POWER_FIELDS = ("epoch_sec", "cpu_mw", "gpu_mw", "combined_mw", "gpu_mhz", "gpu_active",
                "ps_mhz", "e_mhz", "thermal_pressure")


def extract(plist: Path, out: Path) -> int:
    rows = []
    for d in parse_plist_stream(plist.read_bytes()):
        epoch = parse_ts_epoch(d.get("timestamp"))
        if epoch is None:
            continue
        proc, gpu = d.get("processor") or {}, d.get("gpu") or {}
        clock = {c.get("name"): normalize_to_mhz(c.get("freq_hz")) for c in proc.get("clusters") or []}
        idle = gpu.get("idle_ratio")
        rows.append({
            "epoch_sec": epoch, "cpu_mw": proc.get("cpu_power"), "gpu_mw": proc.get("gpu_power"),
            "combined_mw": proc.get("combined_power"), "gpu_mhz": normalize_to_mhz(gpu.get("freq_hz")),
            "gpu_active": None if idle is None else 1.0 - idle,
            "ps_mhz": clock.get("PS-Cluster"), "e_mhz": clock.get("E-Cluster"),
            "thermal_pressure": d.get("thermal_pressure"),
        })
    with out.open("w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=POWER_FIELDS)
        w.writeheader()
        w.writerows({k: ("N/A" if v is None else v) for k, v in r.items()} for r in rows)
    print(f"[analyze_thermal_xover] wrote {len(rows)} samples to {out}")
    return len(rows)


def num(v: str | None) -> float | None:
    try:
        x = float(v) if v not in (None, "", "N/A") else None
    except ValueError:
        return None
    return x if x is not None and math.isfinite(x) else None


def mean(vals: list[float | None]) -> float | None:
    ok = [v for v in vals if v is not None]
    return statistics.fmean(ok) if ok else None


def load_run(bench: Path, power: Path) -> dict[str, Any]:
    with bench.open(encoding="utf-8", newline="") as f:
        rows = list(csv.DictReader(f))
    samples: list[dict[str, str]] = []
    if power.exists():
        with power.open(encoding="utf-8", newline="") as f:
            samples = list(csv.DictReader(f))
    run: dict[str, Any] = {
        "order": list(dict.fromkeys(r["phase"] for r in rows)),
        "meta": (rows[0]["git_commit"], rows[0]["git_dirty"], rows[0]["ac_power"]),
        "swap": (num(rows[0]["swap_used_mb"]), num(rows[-1]["swap_used_mb"])),
        "cond": {},
    }
    for c in CONDS:
        tail = sorted((r for r in rows if r["phase"] == c), key=lambda r: int(r["sec_index"]))[-TAIL_SEC:]
        # Plist timestamps have 1 s resolution: skip the first second so no sample spans the boundary
        lo, hi = float(tail[0]["epoch_sec"]), float(tail[-1]["epoch_sec"])
        pw = [s for s in samples if lo <= float(s["epoch_sec"]) <= hi]

        def med(col: str) -> float | None:
            v = [x for x in (num(r[col]) for r in tail) if x is not None]
            return statistics.median(v) if v else None

        run["cond"][c] = {
            "cpu": med("cpu_gflops"), "gpu": med("gpu_gflops"),
            "busy": mean([num(r["gpu_busy_frac"]) for r in tail]), "n_power": len(pw),
            **{k: mean([num(s[k]) for s in pw]) for k in ("cpu_mw", "gpu_mw", "combined_mw", "gpu_mhz", "ps_mhz", "e_mhz")},
            "pressure": sorted({s["thermal_pressure"] for s in pw}),
        }
    return run


def metrics(run: dict[str, Any]) -> dict[str, float | None]:
    c = run["cond"]
    solo, c12, c11 = c["gpu_solo"], c["comb12"], c["comb11"]
    q12, q11 = c12["gpu"] / solo["gpu"], c11["gpu"] / solo["gpu"]
    enough = min(solo["n_power"], c12["n_power"]) >= MIN_POWER_SAMPLES
    f = c12["gpu_mhz"] / solo["gpu_mhz"] if enough and c12["gpu_mhz"] and solo["gpu_mhz"] else None
    b = c12["busy"] / solo["busy"]
    lost = math.log(q12) if q12 < 1.0 else None
    return {"Q12": q12, "Q11": q11, "CPU12": c12["cpu"] / c["cpu12_solo"]["cpu"], "F": f, "B": b,
            "share_F": math.log(f) / lost if f and lost else None,
            "share_B": math.log(b) / lost if lost else None}


def judge(ms: list[dict[str, float | None]]) -> tuple[str, str]:
    drops = [m["Q12"] < DROP for m in ms]
    if not all(drops):
        return ("불안정" if any(drops) else "재현 안 됨"), "판정하지 않음 (P1 미충족)"
    if any(m["F"] is None for m in ms):
        return "재현", "판정하지 않음 (전력 표본 부족)"
    clock = all(m["F"] <= CLOCK_DROP and m["share_F"] >= SHARE for m in ms)
    starve = all(m["share_B"] >= SHARE and m["Q11"] - m["Q12"] >= SHARE * (1.0 - m["Q12"]) for m in ms)
    if clock != starve:
        return "재현", ("GPU 클럭 저하에 부합 (전력 예산/온도 구분 불가)" if clock else "GPU 제출 지연에 부합")
    return "재현", "미규명"


def self_test() -> None:
    def m(q12: float, q11: float, f: float | None, b: float) -> dict[str, float | None]:
        lost = math.log(q12) if q12 < 1 else None
        return {"Q12": q12, "Q11": q11, "F": f, "B": b,
                "share_F": math.log(f) / lost if f and lost else None,
                "share_B": math.log(b) / lost if lost else None}
    assert judge([m(0.8, 0.82, 0.82, 0.98)] * 4)[1].startswith("GPU 클럭 저하")
    assert judge([m(0.8, 0.98, 0.99, 0.81)] * 4)[1].startswith("GPU 제출 지연")
    assert judge([m(0.8, 0.82, 0.99, 0.99)] * 4) == ("재현", "미규명")
    assert judge([m(0.8, 0.82, 0.82, 0.98)] * 3 + [m(0.8, 0.82, 0.99, 0.98)])[1] == "미규명"
    assert judge([m(0.8, 0.82, None, 0.98)] * 4)[1].startswith("판정하지 않음")
    assert judge([m(0.8, 0.82, 0.82, 0.98)] * 3 + [m(0.97, 1.0, 1.0, 1.0)])[0] == "불안정"
    assert judge([m(0.94, 0.99, 1.0, 0.95)] * 4)[0] == "재현 안 됨"  # submission loss alone
    assert judge([m(1.01, 1.0, 1.0, 1.0)] * 4)[0] == "재현 안 됨"
    print("[analyze_thermal_xover] self-test PASS")


def fmt(v: float | None, spec: str = ".3f") -> str:
    return "N/A" if v is None else f"{v:{spec}}"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--results-dir", default="results")
    ap.add_argument("--prefix", default="thermx", help="Run tags are <prefix>_r1..r4")
    ap.add_argument("--extract", nargs=2, metavar=("PLIST", "CSV"))
    ap.add_argument("--out", default=None)
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        self_test()
        return 0
    if args.extract:
        return 0 if extract(Path(args.extract[0]), Path(args.extract[1])) else 1

    res = Path(args.results_dir)
    tags = [f"{args.prefix}_r{i}" for i in (1, 2, 3, 4)]
    runs = [load_run(res / f"thermal_{t}.csv", res / f"thermal_power_{t}.csv") for t in tags]
    ms = [metrics(r) for r in runs]
    p1, p2 = judge(ms)
    rng = lambda k: f"{min(m[k] for m in ms):.3f}~{max(m[k] for m in ms):.3f}"

    out = [f"# 동시 부하 GPU 저하 재검증 (`{args.prefix}_r1~r4`)", "",
           f"- `(git_commit, git_dirty, ac_power)`: `{sorted({r['meta'] for r in runs})}`",
           f"- 스왑 시작→끝 (MB): {', '.join(f'`{r['swap'][0]}→{r['swap'][1]}`' for r in runs)}",
           "- 기준: PLAN 9.3 (사전 고정). 모든 값은 각 조건의 마지막 10초.", "",
           f"**P1 저하 재현: {p1}** (`Q12` {rng('Q12')}, `Q11` {rng('Q11')})", "",
           f"**P2 원인: {p2}**", "",
           "| Run | 순서 | Q12 | Q11 | CPU12/단독 | F (클럭) | B (점유율) | 클럭 기여율 | 점유율 기여율 |",
           "| --- | --- | --- | --- | --- | --- | --- | --- | --- |"]
    for t, r, m in zip(tags, runs, ms):
        out.append(f"| `{t}` | {' → '.join(r['order'])} | " + " | ".join(
            fmt(m[k]) for k in ("Q12", "Q11", "CPU12", "F", "B", "share_F", "share_B")) + " |")
    out += ["", "## 조건별 기술 통계", "",
            "| Run | 조건 | 위치 | CPU GF/s | GPU GF/s | GPU 점유율 | CPU W | GPU W | 합 W | GPU MHz | PS MHz | E MHz | 전력 표본 | thermal_pressure |",
            "| --- " * 14 + "|"]
    for t, r in zip(tags, runs):
        for c in r["order"]:
            d = r["cond"][c]
            watts = [fmt(None if d[k] is None else d[k] / 1000.0, ".2f") for k in ("cpu_mw", "gpu_mw", "combined_mw")]
            out.append(f"| `{t}` | `{c}` | {r['order'].index(c) + 1} | {fmt(d['cpu'], '.1f')} | {fmt(d['gpu'], '.1f')} | "
                       f"{fmt(d['busy'])} | " + " | ".join(watts) + " | " +
                       " | ".join(fmt(d[k], ".0f") for k in ("gpu_mhz", "ps_mhz", "e_mhz")) +
                       f" | {d['n_power']} | {', '.join(d['pressure']) or 'N/A'} |")
    text = "\n".join(out) + "\n"
    if args.out:
        Path(args.out).write_text(text, encoding="utf-8")
        print(f"[analyze_thermal_xover] wrote {args.out}")
    print(f"P1: {p1} / P2: {p2}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
