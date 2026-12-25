#!/usr/bin/env python3
"""Aggregate multi-run reproducibility CV% and sustained thermal/SoC power-sharing results."""

from __future__ import annotations

import argparse
import csv
import json
import math
from pathlib import Path
from typing import Any

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

from analyze_results import load_jsonl, parallel_blas_leaked


def load_csv(path: Path) -> list[dict[str, str]]:
    if not path.exists():
        return []
    with path.open("r", encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def load_json(path: Path) -> dict[str, Any] | None:
    if not path.exists():
        return None
    with path.open("r", encoding="utf-8") as f:
        return json.load(f)


def to_float(val: str | None) -> float | None:
    if val is None or val == "" or val == "N/A":
        return None
    try:
        x = float(val)
        return x if math.isfinite(x) else None
    except ValueError:
        return None


def find_first(rows: list[dict[str, str]], **conds: str) -> dict[str, str] | None:
    for r in rows:
        if all(r.get(k) == v for k, v in conds.items()):
            return r
    return None


def extract_key_metrics(res_dir: Path, tag: str) -> list[tuple[str, str, float | None]]:
    tiers = load_csv(res_dir / f"cpu_tiers_{tag}.csv")
    rcpu = load_csv(res_dir / f"roofline_cpu_{tag}.csv")
    rgpu = load_csv(res_dir / f"roofline_gpu_{tag}.csv")
    coex = load_csv(res_dir / f"coexec_{tag}.csv")

    def val(rows: list[dict[str, str]], col: str, **conds: str) -> float | None:
        r = find_first(rows, **conds)
        return to_float(r.get(col)) if r else None

    def max_val(rows: list[dict[str, str]], col: str, **conds: str) -> float | None:
        vs = [
            to_float(r.get(col))
            for r in rows
            if all(r.get(k) == v for k, v in conds.items())
        ]
        vs = [v for v in vs if v is not None]
        return max(vs) if vs else None

    metrics: list[tuple[str, str, float | None]] = [
        ("cpu_tiers: dep_fp32_fma (UI 1T)", "ns_per_op",
         val(tiers, "median", experiment="single_dep_latency", kernel="dep_fp32_fma", qos_req="USER_INTERACTIVE")),
        ("cpu_tiers: dep_int_shiftxor (UI 1T)", "ns_per_op",
         val(tiers, "median", experiment="single_dep_latency", kernel="dep_int_shiftxor", qos_req="USER_INTERACTIVE")),
        ("cpu_tiers: indep_fp32_fma (UI 1T)", "gflops",
         val(tiers, "median", experiment="single_indep_throughput", kernel="indep_fp32_fma", qos_req="USER_INTERACTIVE")),
        ("cpu_tiers: chase_128KB (UI 1T)", "ns_per_hop",
         val(tiers, "median", experiment="cache_pointer_chase", qos_req="USER_INTERACTIVE", working_set_bytes="131072")),
        ("cpu_tiers: chase_160KB (UI 1T)", "ns_per_hop",
         val(tiers, "median", experiment="cache_pointer_chase", qos_req="USER_INTERACTIVE", working_set_bytes="163840")),
        ("cpu_tiers: chase_16MB (UI 1T)", "ns_per_hop",
         val(tiers, "median", experiment="cache_pointer_chase", qos_req="USER_INTERACTIVE", working_set_bytes="16777216")),
        ("cpu_tiers: sweep UI T=2", "total_gflops",
         val(tiers, "median", experiment="thread_sweep", qos_req="USER_INTERACTIVE", threads="2")),
        ("cpu_tiers: sweep UI T=6", "total_gflops",
         val(tiers, "median", experiment="thread_sweep", qos_req="USER_INTERACTIVE", threads="6")),
        ("cpu_tiers: sweep UI T=12", "total_gflops",
         val(tiers, "median", experiment="thread_sweep", qos_req="USER_INTERACTIVE", threads="12")),
        ("cpu_tiers: sweep BG T=12", "total_gflops",
         val(tiers, "median", experiment="thread_sweep", qos_req="BACKGROUND", threads="12")),
        ("cpu_tiers: mixed bg_p4_stream chase_16MB", "ns_per_hop",
         val(tiers, "median", experiment="mixed_interference", kernel="chase_16mb", threads="1", bg_profile="bg_p4_stream")),
        ("cpu_tiers: mixed bg_e6_stream chase_16MB", "ns_per_hop",
         val(tiers, "median", experiment="mixed_interference", kernel="chase_16mb", threads="1", bg_profile="bg_e6_stream")),
        ("roofline_cpu: stream_scale max (128MB)", "GB/s",
         max_val(rcpu, "bandwidth_median_gbps", kernel="stream_scale")),
        ("roofline_cpu: stream_triad max (128MB)", "GB/s",
         max_val(rcpu, "bandwidth_median_gbps", kernel="stream_triad")),
        ("roofline_cpu: neon_fp32_fma_peak (12T)", "GFLOP/s",
         val(rcpu, "gflops_median", kernel="neon_fp32_fma_peak", threads="12")),
        ("roofline_cpu: accelerate_sgemm_mt (N=2048)", "GFLOP/s",
         val(rcpu, "gflops_median", kernel="accelerate_sgemm_mt", problem_size="2048")),
        ("roofline_cpu: accelerate_sgemm_par (T=2)", "GFLOP/s",
         val(rcpu, "gflops_median", kernel="accelerate_sgemm_parallel", threads="2", problem_size="1024")),
        ("roofline_cpu: accelerate_sgemm_par (T=12)", "GFLOP/s",
         val(rcpu, "gflops_median", kernel="accelerate_sgemm_parallel", threads="12", problem_size="1024")),
        ("roofline_gpu: gpu_stream_triad (128MB)", "GB/s",
         val(rgpu, "bandwidth_median_gbps", kernel="gpu_stream_triad")),
        ("roofline_gpu: gpu_fp32_fma_peak", "GFLOP/s",
         val(rgpu, "gflops_median", kernel="gpu_fp32_fma_peak")),
        ("roofline_gpu: gpu_fp16_fma_peak", "GFLOP/s",
         val(rgpu, "gflops_median", kernel="gpu_fp16_fma_peak")),
        ("roofline_gpu: mps_sgemm FP32 (N=2048)", "GFLOP/s",
         val(rgpu, "gflops_median", kernel="mps_sgemm", problem_size="2048")),
        ("roofline_gpu: mps_hgemm FP16 (N=2048)", "GFLOP/s",
         val(rgpu, "gflops_median", kernel="mps_hgemm", problem_size="2048")),
        ("coexec: solo GPU triad (256MB)", "GB/s",
         val(coex, "gpu_median", experiment="dual_stream_bw", cpu_workload="none")),
        ("coexec: UI 1T + GPU combined", "GB/s",
         val(coex, "combined_bw_gbps", experiment="dual_stream_bw", cpu_workload="cpu_stream_triad", gpu_workload="gpu_stream_triad", cpu_qos="USER_INTERACTIVE", cpu_threads="1")),
        ("coexec: UI 6T + GPU combined", "GB/s",
         val(coex, "combined_bw_gbps", experiment="dual_stream_bw", cpu_workload="cpu_stream_triad", gpu_workload="gpu_stream_triad", cpu_qos="USER_INTERACTIVE", cpu_threads="6")),
        ("coexec: UI 12T + GPU combined", "GB/s",
         val(coex, "combined_bw_gbps", experiment="dual_stream_bw", cpu_workload="cpu_stream_triad", gpu_workload="gpu_stream_triad", cpu_qos="USER_INTERACTIVE", cpu_threads="12")),
        ("coexec: BG 6T + GPU combined", "GB/s",
         val(coex, "combined_bw_gbps", experiment="dual_stream_bw", cpu_workload="cpu_stream_triad", gpu_workload="gpu_stream_triad", cpu_qos="BACKGROUND", cpu_threads="6")),
    ]
    return metrics


def summarize_phase(rows: list[dict[str, str]], phase: str, col: str) -> dict[str, float] | None:
    pts = []
    for r in rows:
        if r.get("phase") == phase:
            v = to_float(r.get(col))
            if v is not None:
                pts.append((int(r["sec_index"]), v))
    if not pts:
        return None
    pts.sort(key=lambda x: x[0])
    n = len(pts)
    vals = [v for _, v in pts]
    burst_n = min(5, max(1, n // 4))
    tail_n = min(10, max(1, n // 4))
    burst = float(np.median(vals[:burst_n]))
    mid = float(np.median(vals[n // 3 : max(n // 3 + 1, 2 * n // 3)]))
    tail = float(np.median(vals[-tail_n:]))
    return {
        "n_sec": float(n),
        "burst_med": burst,
        "mid_med": mid,
        "tail_med": tail,
        "overall_med": float(np.median(vals)),
        "min": float(np.min(vals)),
        "max": float(np.max(vals)),
        "retention_pct": (tail / burst * 100.0) if burst > 0 else float("nan"),
    }


def plot_thermal(rows: list[dict[str, str]], out_png: Path, tag: str) -> None:
    def series(phase: str, col: str) -> tuple[list[int], list[float]]:
        pts = [
            (int(r["sec_index"]), float(r[col]))
            for r in rows
            if r.get("phase") == phase and to_float(r.get(col)) is not None
        ]
        pts.sort(key=lambda x: x[0])
        return [p[0] for p in pts], [p[1] for p in pts]

    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(9.6, 6.4), dpi=150, sharex=True)

    x1, y1 = series("cpu_12t_neon_solo", "cpu_gflops")
    x2, y2 = series("soc_combined_cpu12t_gpu", "cpu_gflops")
    if x1:
        ax1.plot(x1, y1, "-", color="#1f77b4", linewidth=1.8, label="CPU 12T NEON Solo")
    if x2:
        ax1.plot(x2, y2, "--", color="#d62728", linewidth=1.8, label="CPU 12T NEON (+ GPU N=2048 Active)")
    ax1.set_ylabel("CPU Throughput (GFLOP/s)")
    ax1.set_title(f"Apple M6 Sustained Thermal & SoC Power-Budget Behavior ({tag})")
    ax1.grid(True, linestyle="--", linewidth=0.5, alpha=0.45)
    ax1.legend(loc="best", fontsize=8.5)

    gx1, gy1 = series("gpu_mps_fp32_solo", "gpu_gflops")
    gx2, gy2 = series("soc_combined_cpu12t_gpu", "gpu_gflops")
    if gx1:
        ax2.plot(gx1, gy1, "-", color="#2ca02c", linewidth=1.8, label="GPU MPS FP32 N=2048 Solo")
    if gx2:
        ax2.plot(gx2, gy2, "--", color="#ff7f0e", linewidth=1.8, label="GPU MPS FP32 N=2048 (+ CPU 12T Active)")
    ax2.set_xlabel("Phase Time (seconds)")
    ax2.set_ylabel("GPU Throughput (GFLOP/s)")
    ax2.grid(True, linestyle="--", linewidth=0.5, alpha=0.45)
    ax2.legend(loc="best", fontsize=8.5)

    fig.tight_layout()
    fig.savefig(out_png)
    plt.close(fig)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--results-dir", default="results")
    parser.add_argument("--run-tags", default="", help="Comma-separated run tags for CV%")
    parser.add_argument("--thermal-tag", default="v3")
    parser.add_argument("--out-tag", default="v3")
    parser.add_argument("--out-dir", default=None)
    args = parser.parse_args()

    res_dir = Path(args.results_dir)
    out_dir = Path(args.out_dir) if args.out_dir else res_dir
    out_dir.mkdir(parents=True, exist_ok=True)
    run_tags = [t.strip() for t in args.run_tags.split(",") if t.strip()]

    lines: list[str] = []
    lines.append(f"# `m6-arch-bench` 재현성(CV%) 및 장시간 열 안정성 분석 (`{args.out_tag}`)")
    lines.append("")
    lines.append("> `sudo powermetrics` 미실행 상태이므로 `freq_mhz` / `power_mw` / 실제 클러스터 거주율은 `N/A`로 유지한다.")
    lines.append("")

    # 1. Reproducibility table
    repro_csv_rows: list[dict[str, Any]] = []
    if run_tags:
        per_run = {t: extract_key_metrics(res_dir, t) for t in run_tags}
        metas = [load_json(res_dir / f"cpu_tiers_{t}_meta.json") for t in run_tags]
        commits = sorted({(m.get("git_commit"), m.get("git_dirty")) for m in metas if m})
        lines.append(f"## 1. 독립 반복 재현성 (`N={len(run_tags)}`: {', '.join(f'`{t}`' for t in run_tags)})")
        lines.append("")
        lines.append(f"- 메타데이터 `(git_commit, git_dirty)`: `{commits}`")
        lines.append("")
        hdr = "| Metric | Unit | " + " | ".join(run_tags) + " | Mean | Median | Std | CV (%) |"
        sep = "| --- | --- | " + " | ".join(["---"] * (len(run_tags) + 4)) + " |"
        lines.extend([hdr, sep])

        n_metrics = len(per_run[run_tags[0]])
        for i in range(n_metrics):
            label, unit, _ = per_run[run_tags[0]][i]
            vals = [per_run[t][i][2] for t in run_tags]
            valid = [v for v in vals if v is not None]
            row_dict: dict[str, Any] = {"metric": label, "unit": unit}
            for t, v in zip(run_tags, vals):
                row_dict[t] = f"{v:.4f}" if v is not None else "N/A"
            if len(valid) >= 2:
                arr = np.array(valid, dtype=float)
                mean = float(np.mean(arr))
                med = float(np.median(arr))
                std = float(np.std(arr, ddof=1))
                cv = (std / mean * 100.0) if mean != 0 else float("nan")
                row_dict.update({
                    "mean": f"{mean:.4f}",
                    "median": f"{med:.4f}",
                    "std": f"{std:.4f}",
                    "cv_pct": f"{cv:.2f}" if math.isfinite(cv) else "N/A",
                })
                cv_str = f"**{cv:.2f}%**" if math.isfinite(cv) else "N/A"
                cells = [f"{v:.3f}" if v is not None else "N/A" for v in vals]
                lines.append(f"| `{label}` | `{unit}` | " + " | ".join(cells) + f" | {mean:.3f} | {med:.3f} | {std:.3f} | {cv_str} |")
            else:
                row_dict.update({"mean": "N/A", "median": "N/A", "std": "N/A", "cv_pct": "N/A"})
                cells = [f"{v:.3f}" if v is not None else "N/A" for v in vals]
                lines.append(f"| `{label}` | `{unit}` | " + " | ".join(cells) + " | N/A | N/A | N/A | N/A |")
            repro_csv_rows.append(row_dict)
        lines.append("")

        if any(m.get("git_dirty") for m in metas if m):
            lines.append("- **절차 위반 고지**: PLAN 7.1은 클린 커밋 실행을 요구하지만 위 실행은 `git_dirty=true`였다. 실행 바이너리의 소스를 커밋만으로 특정할 수 없다.")
        if any(parallel_blas_leaked(load_jsonl(res_dir / f"roofline_cpu_{t}.jsonl")) for t in run_tags):
            lines.append("- **무효 지표**: `accelerate_sgemm_par` 행은 BLAS 스레드 설정이 워커에 적용되지 않은 구버전 결과다.")
        lines.append("")

        repro_csv = out_dir / f"reproducibility_{args.out_tag}.csv"
        fieldnames = ["metric", "unit"] + run_tags + ["mean", "median", "std", "cv_pct"]
        with repro_csv.open("w", encoding="utf-8", newline="") as f:
            w = csv.DictWriter(f, fieldnames=fieldnames)
            w.writeheader()
            w.writerows(repro_csv_rows)

    # 2. Sustained thermal & SoC power-sharing analysis
    t_rows = load_csv(res_dir / f"thermal_{args.thermal_tag}.csv")
    if t_rows:
        out_png = out_dir / f"thermal_sustained_{args.out_tag}.png"
        plot_thermal(t_rows, out_png, args.out_tag)
        lines.append(f"## 2. 장시간 연속 부하 열 안정성 및 SoC 전력 예산 공유 (`thermal_{args.thermal_tag}`)")
        lines.append("")
        lines.append(f"- 시계열 플롯: `{out_png.name}`")
        lines.append("")
        c_solo = summarize_phase(t_rows, "cpu_12t_neon_solo", "cpu_gflops")
        g_solo = summarize_phase(t_rows, "gpu_mps_fp32_solo", "gpu_gflops")
        c_comb = summarize_phase(t_rows, "soc_combined_cpu12t_gpu", "cpu_gflops")
        g_comb = summarize_phase(t_rows, "soc_combined_cpu12t_gpu", "gpu_gflops")

        lines.append("| Phase | Device | Duration (s) | Burst Med (GF/s) | Mid Med (GF/s) | Tail Med (GF/s) | Min / Max | Tail/Burst (%) | Combined/Solo (%) |")
        lines.append("| --- | --- | --- | --- | --- | --- | --- | --- | --- |")

        def add_trow(phase: str, dev: str, st: dict[str, float] | None, ref: dict[str, float] | None) -> None:
            if not st:
                return
            cs = f"{st['tail_med'] / ref['tail_med'] * 100.0:.1f}%" if (ref and ref["tail_med"] > 0) else "N/A"
            lines.append(
                f"| `{phase}` | `{dev}` | `{int(st['n_sec'])}` | {st['burst_med']:.1f} | "
                f"{st['mid_med']:.1f} | {st['tail_med']:.1f} | {st['min']:.1f} / {st['max']:.1f} | "
                f"{st['retention_pct']:.1f}% | {cs} |"
            )

        add_trow("cpu_12t_neon_solo", "CPU 12T", c_solo, None)
        add_trow("gpu_mps_fp32_solo", "Metal GPU", g_solo, None)
        add_trow("soc_combined_cpu12t_gpu", "CPU 12T", c_comb, c_solo)
        add_trow("soc_combined_cpu12t_gpu", "Metal GPU", g_comb, g_solo)
        lines.append("")

        t_meta = load_json(res_dir / f"thermal_{args.thermal_tag}_meta.json")
        if t_meta:
            ss, se = t_meta.get("swap_start"), t_meta.get("swap_end")
            if ss and se:
                lines.append(f"- Swap (`vm.swapusage`): start `{ss['used_mb']:.2f} MB` → end `{se['used_mb']:.2f} MB`")
        lines.append("- 참고: `cpu_12t_neon_solo`/`soc_combined`의 CPU 스레드는 레지스터 상주 FMA라 CPU발 메모리 대역폭 경합은 배제된다. 다만 단일 실행·고정 페이즈 순서이고, GPU 제출 스레드가 CPU 12T와 코어를 다투며, 이 구간의 전력·클럭을 재지 않았으므로 저하 원인(열/전력 예산 공유)은 가설이며 미규명이다.")
        lines.append("")

    out_md = out_dir / f"reproducibility_and_thermal_{args.out_tag}.md"
    out_md.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"[analyze_repro_thermal] wrote {out_md}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
