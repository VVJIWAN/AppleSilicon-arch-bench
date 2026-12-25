#!/usr/bin/env python3
"""Apply the pre-registered PLAN.md section 8 criteria to sgemm_footprint runs."""

from __future__ import annotations

import argparse
import csv
import statistics
from pathlib import Path

COLLAPSE = 0.70
RECOVER = 0.85
JUDGE_T = 4
LAYOUTS = ("private", "shared_ab", "padded")

Ratios = list[dict[tuple[str, int, int], float]]  # one dict per run: (layout, N, T) -> R


def load_ratios(path: Path) -> tuple[dict[tuple[str, int, int], float], dict[tuple[str, int, int], float], tuple[str, str]]:
    with path.open(encoding="utf-8", newline="") as f:
        rows = list(csv.DictReader(f))
    gf = {(r["layout"], int(r["n"]), int(r["threads"])): float(r["gflops_median"]) for r in rows}
    ratio = {(l, n, t): v / gf[(l, n, 1)] for (l, n, t), v in gf.items()}
    return gf, ratio, (rows[0]["git_commit"], rows[0]["git_dirty"])


def classify(r: float) -> str:
    return "급락" if r < COLLAPSE else ("정상" if r >= RECOVER else "중간")


def cell_state(runs: Ratios, layout: str, n: int) -> str:
    states = {classify(run[(layout, n, JUDGE_T)]) for run in runs}
    return states.pop() if len(states) == 1 else "불안정"


def judge(runs: Ratios) -> tuple[str, list[str]]:
    s = {(l, n): cell_state(runs, l, n) for l in LAYOUTS for n in (1008, 1024, 1040, 1152, 1280)}
    notes = [f"`{l}` N={n}: {v}" for (l, n), v in s.items()]
    if s[("private", 1024)] != "급락":
        return "미규명 (`private` N=1024의 급락이 일관되게 재현되지 않음)", notes
    larger = [s[("private", n)] for n in (1152, 1280)]
    persists = all(v == "급락" for v in larger)
    local = s[("private", 1008)] == s[("private", 1040)] == "정상"
    shared, padded = s[("shared_ab", 1024)], s[("padded", 1024)]
    fits = []
    if persists and shared == "정상" and padded == "급락":
        fits.append("H1 용량 압박")
    if local and padded == "정상":
        fits.append("H2 주소 충돌")
    if persists and shared == "급락" and padded == "급락":
        fits.append("H3 BLAS 내부 버퍼/동기화")
    return (f"{fits[0]}과 부합 (하드웨어 카운터 부재로 확정 아님)" if len(fits) == 1 else "미규명 (단일 가설과 맞지 않음)"), notes


def judge_confirm(runs: Ratios) -> list[str]:
    """PLAN 8.5: every run must match H1 in every cell; 512 is the negative control."""
    control = all(classify(run[("private", 512, JUDGE_T)]) == "정상" for run in runs)

    def verdict(ns: tuple[int, ...]) -> str:
        misses = []
        for n in ns:
            for i, run in enumerate(runs, 1):
                p, s, d = (run[(l, n, JUDGE_T)] for l in LAYOUTS)
                if p >= COLLAPSE:
                    misses.append(f"r{i} N={n} private R={p:.2f}")
                if s < RECOVER:
                    misses.append(f"r{i} N={n} shared_ab R={s:.2f}")
                if d >= RECOVER:
                    misses.append(f"r{i} N={n} padded R={d:.2f}")
        if not control:
            return "무효 (음성 대조군 `N=512` 실패)"
        return "H1 예측 확증" if not misses else "H1 예측 미확증 (" + "; ".join(misses) + ")"

    return [f"**주 판정 (`N=1152, 1280`): {verdict((1152, 1280))}**", "",
            f"**보조 판정 (처음 재는 `N=1216, 1408`): {verdict((1216, 1408))}**"]


def self_test() -> None:
    def fake(collapsed: set[tuple[str, int]]) -> dict[tuple[str, int, int], float]:
        return {(l, n, JUDGE_T): (0.4 if (l, n) in collapsed else 1.0)
                for l in LAYOUTS for n in (1008, 1024, 1040, 1152, 1280)}
    big = (1024, 1152, 1280)
    h1 = fake({(l, n) for l in ("private", "padded") for n in big})
    h2 = fake({("private", 1024), ("shared_ab", 1024)})
    h3 = fake({(l, n) for l in LAYOUTS for n in big})
    assert judge([h1] * 3)[0].startswith("H1")
    assert judge([h2] * 3)[0].startswith("H2")
    assert judge([h3] * 3)[0].startswith("H3")
    assert judge([h1, h1, h2])[0].startswith("미규명")
    assert judge([fake(set())] * 3)[0].startswith("미규명")
    def cf(over: dict[tuple[str, int], float]) -> dict[tuple[str, int, int], float]:
        base = {"private": 0.5, "shared_ab": 1.0, "padded": 0.5}
        r = {(l, n, JUDGE_T): base[l] for l in LAYOUTS for n in (1152, 1216, 1280, 1408)}
        r[("private", 512, JUDGE_T)] = 1.1
        r.update({(l, n, JUDGE_T): v for (l, n), v in over.items()})
        return r
    ok = judge_confirm([cf({})] * 3)
    assert "예측 확증" in ok[0] and "예측 확증" in ok[2]
    for bad in ({("private", 1152): 0.71}, {("shared_ab", 1280): 0.84}, {("padded", 1280): 0.9}):
        res = judge_confirm([cf({}), cf({}), cf(bad)])
        assert "미확증" in res[0] and "예측 확증" in res[2]
    assert "무효" in judge_confirm([cf({("private", 512): 0.8})] * 3)[0]
    print("[analyze_sgemm_footprint] self-test PASS")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--results-dir", default="results")
    ap.add_argument("--run-tags", default="", help="Comma-separated run tags")
    ap.add_argument("--out", default=None, help="Output Markdown path")
    ap.add_argument("--confirm", action="store_true", help="Apply the PLAN 8.5 confirmatory criteria")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        self_test()
        return 0

    tags = [t.strip() for t in args.run_tags.split(",") if t.strip()]
    if not tags:
        ap.error("--run-tags is required")
    loaded = [load_ratios(Path(args.results_dir) / f"sgemm_footprint_{t}.csv") for t in tags]
    gfs, runs = [x[0] for x in loaded], [x[1] for x in loaded]
    ns = sorted({k[1] for k in runs[0]})
    ts = sorted({k[2] for k in runs[0]})

    out = [f"# SGEMM 다중 스레드 급락 원인 분리 (`{', '.join(tags)}`)", "",
           f"- `(git_commit, git_dirty)`: `{sorted({x[2] for x in loaded})}`",
           f"- 기준(PLAN {'8.5' if args.confirm else '8.3'}, 사전 고정): `T={JUDGE_T}`에서 급락 `R < {COLLAPSE:.2f}`, 정상/회복 `R >= {RECOVER:.2f}`", ""]
    if args.confirm:
        if not {512, 1152, 1216, 1280, 1408} <= set(ns) or len(tags) != 3:
            ap.error("--confirm needs exactly 3 '--suite confirm' runs")
        out += [*judge_confirm(runs), ""]
    elif {1008, 1024, 1040, 1152, 1280} <= set(ns) and len(tags) >= 3:
        verdict, notes = judge(runs)
        out += [f"**판정: {verdict}**", "", *(f"- {n}" for n in notes), ""]
    else:
        out += ["**판정: 해당 없음** (본 측정 `N` 구간과 3회 반복이 필요함)", ""]
    for layout in LAYOUTS:
        out += [f"## `{layout}`: 합산 GFLOP/s 중앙값 (R 최소~최대)", "",
                "| N | " + " | ".join(f"{t}T" for t in ts) + " |", "| --- |" + " --- |" * len(ts)]
        for n in ns:
            cells = []
            for t in ts:
                k = (layout, n, t)
                rr = [r[k] for r in runs]
                med = statistics.median(g[k] for g in gfs)
                cells.append(f"{med:.0f}" if t == 1 else f"{med:.0f} ({min(rr):.2f}~{max(rr):.2f})")
            out.append(f"| `{n}` | " + " | ".join(cells) + " |")
        out.append("")
    text = "\n".join(out)
    if args.out:
        Path(args.out).write_text(text, encoding="utf-8")
        print(f"[analyze_sgemm_footprint] wrote {args.out}")
    else:
        print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
