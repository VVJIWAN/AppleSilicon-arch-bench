#!/usr/bin/env python3
"""Analyze m6-arch-bench CSV/JSON outputs and generate summary Markdown + plots."""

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


def load_jsonl(path: Path) -> list[dict[str, Any]]:
    if not path.exists():
        return []
    with path.open("r", encoding="utf-8") as f:
        return [json.loads(line) for line in f if line.strip()]


def fmt_opt(val: Any) -> str:
    if val is None or val == "" or val == "N/A":
        return "N/A"
    return str(val)


def to_float(val: str | None) -> float | None:
    if val is None or val == "" or val == "N/A":
        return None
    try:
        x = float(val)
        return x if math.isfinite(x) else None
    except ValueError:
        return None


def fmt_bytes(b: int) -> str:
    if b >= 1024 * 1024:
        return f"{b // (1024 * 1024)}MB"
    if b >= 1024:
        return f"{b // 1024}KB"
    return f"{b}B"


def infer_tier_from_cache(curve: list[tuple[int, float]]) -> tuple[str, str]:
    """Heuristic L1D-step tier inference. NOT PMU ground truth.

    The label uses the L1D step only. The L2 jump (>= 12MB vs the 4MB baseline, >= 1.35x)
    is reported as evidence but does not affect the label.

    Every tier's L1D holds <= 64KB, so that region should be flat. When clock changes make it
    uneven, the slowest plateau value is the baseline, so a fast outlier cannot fake a step.
    A curve that falls back below the threshold after its first step is not a cache-capacity
    curve (the thread migrated between tiers) and is labelled Ambiguous.
    """
    if not curve:
        return ("N/A", "no cache curve")
    curve = sorted(curve, key=lambda x: x[0])
    base_pts = [lat for sz, lat in curve if sz <= 65536]
    if not base_pts:
        return ("확인 불가", "missing <=64KB baseline")
    base = max(base_pts)

    l1_jump_sz = None
    non_monotonic = False
    for sz, lat in curve:
        if not 65536 < sz <= 262144:
            continue
        if lat >= base * 1.45:
            if l1_jump_sz is None:
                l1_jump_sz = sz
        elif l1_jump_sz is not None:
            non_monotonic = True

    pmap = {sz: lat for sz, lat in curve}
    l2_base = pmap.get(4 * 1024 * 1024)
    l2_jump_sz = None
    if l2_base is not None:
        for sz, lat in curve:
            if sz >= 12 * 1024 * 1024 and lat >= l2_base * 1.35:
                l2_jump_sz = sz
                break

    if l1_jump_sz is None:
        inferred = "Ambiguous (no L1D jump <=256KB)"
    elif non_monotonic:
        inferred = "Ambiguous (non-monotonic: tier migration)"
    elif l1_jump_sz <= 81920:
        inferred = "Performance candidate (L1D<=64KB)"
    elif l1_jump_sz <= 114688:
        inferred = "Efficiency candidate (L1D<=96KB)"
    elif l1_jump_sz <= 196608:
        inferred = "Super candidate (L1D<=128KB)"
    else:
        inferred = "Ambiguous (L1D jump >192KB)"

    detail = (
        f"base={base:.2f}ns, "
        f"L1_jump={fmt_bytes(l1_jump_sz) if l1_jump_sz else 'N/A'}, "
        f"L2_jump={fmt_bytes(l2_jump_sz) if l2_jump_sz else 'N/A'}"
    )
    return (inferred, detail)


def generate_cache_tiers_plot(tier_rows: list[dict[str, str]], out_png: Path, tag: str) -> bool:
    par_rows = [
        r for r in tier_rows
        if r.get("experiment") == "parallel_tier_fingerprint" and r.get("kernel") == "ptr_chase_128b"
    ]
    occ_rows = [
        r for r in tier_rows
        if r.get("experiment") == "occupancy_tier_probe" and r.get("kernel") == "ptr_chase_128b"
    ]
    if par_rows:
        src_rows = par_rows
        use_bg = True
        title_kind = "6-Thread Uninterrupted S/P/E Fingerprint"
    elif occ_rows:
        src_rows = occ_rows
        use_bg = True
        title_kind = "Occupancy-Forced Tier Probe"
    else:
        src_rows = [
            r for r in tier_rows
            if r.get("experiment") == "cache_pointer_chase" and r.get("kernel") == "ptr_chase_128b"
        ]
        use_bg = False
        title_kind = "QoS Pointer Chase"
    if not src_rows:
        return False

    series: dict[str, list[tuple[int, float]]] = {}
    for r in src_rows:
        key = r["bg_profile"] if use_bg else r["qos_req"]
        ws = int(r["working_set_bytes"])
        med = to_float(r["median"])
        if med is not None:
            series.setdefault(key, []).append((ws, med))

    fig, ax = plt.subplots(figsize=(10.0, 5.8), dpi=150)
    if par_rows:
        ui_colors = ["#1f77b4", "#2ca02c", "#d62728", "#ff7f0e", "#8c564b", "#17becf"]
        bg_colors = ["#9467bd", "#7f7f7f", "#bcbd22", "#e377c2", "#6a3d9a", "#a6cee3"]
        ui_idx, bg_idx = 0, 0
        for label, pts in sorted(series.items()):
            pts = sorted(pts, key=lambda x: x[0])
            xs = [p[0] / 1024.0 for p in pts]
            ys = [p[1] for p in pts]
            if label.startswith("par6_ui_"):
                c = ui_colors[ui_idx % len(ui_colors)]
                ui_idx += 1
                ls, mk, alpha = "-", "o", 0.92
            else:
                c = bg_colors[bg_idx % len(bg_colors)]
                bg_idx += 1
                ls, mk, alpha = "--", "s", 0.65
            ax.semilogx(xs, ys, linestyle=ls, marker=mk, markersize=3.8, linewidth=1.4,
                        color=c, alpha=alpha, label=label, base=2)
    else:
        palette = ["#1f77b4", "#d62728", "#2ca02c", "#9467bd", "#ff7f0e", "#8c564b"]
        for idx, (label, pts) in enumerate(sorted(series.items())):
            pts = sorted(pts, key=lambda x: x[0])
            xs = [p[0] / 1024.0 for p in pts]
            ys = [p[1] for p in pts]
            ax.semilogx(xs, ys, marker="o", markersize=4.5, linewidth=1.7,
                        color=palette[idx % len(palette)], label=label, base=2)

    ymin, ymax = ax.get_ylim()
    for kb, name, col in [
        (64, "P L1D\n64KB", "#d62728"),
        (96, "E L1D\n96KB", "#9467bd"),
        (128, "S L1D\n128KB", "#1f77b4"),
        (8192, "E L2\n8MB", "#9467bd"),
        (20480, "S/P L2\n20MB", "#1f77b4"),
    ]:
        ax.axvline(kb, color=col, linestyle="--", linewidth=0.9, alpha=0.45)
        ax.text(kb, ymax * 0.96, name, fontsize=6.5, color=col,
                ha="center", va="top", alpha=0.85)

    ax.set_xlabel("Working Set Size (KB, log2)")
    ax.set_ylabel("Pointer Chase Latency (ns/hop)")
    ax.set_title(f"Apple M6 Cache Hierarchy Fingerprint — {title_kind} ({tag})")
    ax.grid(True, which="both", linestyle="--", linewidth=0.5, alpha=0.4)
    ax.legend(loc="upper left", fontsize=7.0, ncol=2 if par_rows else 1)
    fig.tight_layout()
    fig.savefig(out_png)
    plt.close(fig)
    return True


def parallel_blas_leaked(cpu_jsonl: list[dict[str, Any]]) -> bool:
    """True when the T=1 'single-threaded' sgemm used >1.5 CPUs.

    BLASSetThreading is thread-local; early runs set it only on the main thread, so their
    accelerate_sgemm_st / _parallel rows were really multi-threaded (and the _st
    eff_cpu_threads was a hardcoded 1.0).
    """
    return any(
        o.get("kernel") == "accelerate_sgemm_parallel" and o.get("threads") == 1
        and (o.get("eff_cpu_threads") or 0) > 1.5
        for o in cpu_jsonl
    )


def generate_roofline_plot(
    cpu_rows: list[dict[str, str]],
    gpu_rows: list[dict[str, str]],
    out_png: Path,
    tag: str,
    blas_leaked: bool = False,
) -> dict[str, Any]:
    summary: dict[str, Any] = {
        "cpu_bw_gbps": None,
        "gpu_bw_gbps": None,
        "cpu_neon_peak_gflops": None,
        "cpu_neon_fixed_gflops": None,
        "cpu_accel_peak_gflops": None,
        "cpu_accel_par_peak_gflops": None,
        "gpu_mps_fp32_peak_gflops": None,
        "gpu_mps_fp16_peak_gflops": None,
        "gpu_fp32_fma_peak_gflops": None,
        "gpu_fp16_fma_peak_gflops": None,
    }

    cpu_stream = [
        r for r in cpu_rows
        if r.get("kernel", "").startswith("stream_") and to_float(r.get("bandwidth_median_gbps"))
    ]
    if cpu_stream:
        summary["cpu_bw_gbps"] = max(float(r["bandwidth_median_gbps"]) for r in cpu_stream)

    gpu_stream = [
        r for r in gpu_rows
        if r.get("kernel", "").startswith("gpu_stream_") and to_float(r.get("bandwidth_median_gbps"))
    ]
    if gpu_stream:
        summary["gpu_bw_gbps"] = max(float(r["bandwidth_median_gbps"]) for r in gpu_stream)

    def max_gf(rows: list[dict[str, str]], kernel: str) -> float | None:
        vals = [float(r["gflops_median"]) for r in rows if r.get("kernel") == kernel and to_float(r.get("gflops_median"))]
        return max(vals) if vals else None

    summary["cpu_neon_fixed_gflops"] = max_gf(cpu_rows, "neon_fp32_fma_peak")
    summary["cpu_neon_peak_gflops"] = max_gf(cpu_rows, "neon_fp32_fma_peak_dyn")
    summary["cpu_accel_peak_gflops"] = (
        max_gf(cpu_rows, "accelerate_sgemm_mt") or max_gf(cpu_rows, "accelerate_sgemm")
    )
    summary["cpu_accel_par_peak_gflops"] = (
        None if blas_leaked else max_gf(cpu_rows, "accelerate_sgemm_parallel")
    )
    summary["gpu_mps_fp32_peak_gflops"] = max_gf(gpu_rows, "mps_sgemm")
    summary["gpu_mps_fp16_peak_gflops"] = max_gf(gpu_rows, "mps_hgemm")
    summary["gpu_fp32_fma_peak_gflops"] = max_gf(gpu_rows, "gpu_fp32_fma_peak")
    summary["gpu_fp16_fma_peak_gflops"] = max_gf(gpu_rows, "gpu_fp16_fma_peak")

    fig, ax = plt.subplots(figsize=(9.6, 6.0), dpi=150)
    ai_grid = np.logspace(-2, 3.3, 400)

    neon_roof = summary["cpu_neon_peak_gflops"] or summary["cpu_neon_fixed_gflops"]
    if summary["cpu_bw_gbps"] and neon_roof:
        bw, pk = summary["cpu_bw_gbps"], neon_roof
        neon_kind = "roof" if summary["cpu_neon_peak_gflops"] else "fixed-work, lower bound"
        ax.loglog(ai_grid, np.minimum(pk, bw * ai_grid), "--", color="#1f77b4", linewidth=1.6,
                  label=f"CPU NEON {neon_kind} ({bw:.1f} GB/s, {pk:.1f} GFLOP/s)")

    if summary["gpu_bw_gbps"] and summary["gpu_mps_fp32_peak_gflops"]:
        bw, pk = summary["gpu_bw_gbps"], summary["gpu_mps_fp32_peak_gflops"]
        ax.loglog(ai_grid, np.minimum(pk, bw * ai_grid), "-", color="#d62728", linewidth=1.8,
                  label=f"GPU MPS FP32 roof ({bw:.1f} GB/s, {pk:.1f} GFLOP/s)")

    if summary["gpu_fp32_fma_peak_gflops"]:
        ax.axhline(summary["gpu_fp32_fma_peak_gflops"], color="#d62728", linestyle=":", linewidth=1.2,
                   label=f"GPU FP32 FMA ALU ({summary['gpu_fp32_fma_peak_gflops']:.0f} GFLOP/s)")

    if summary["gpu_fp16_fma_peak_gflops"]:
        ax.axhline(summary["gpu_fp16_fma_peak_gflops"], color="#9467bd", linestyle=":", linewidth=1.2,
                   label=f"GPU FP16 FMA ALU ({summary['gpu_fp16_fma_peak_gflops']:.0f} GFLOP/s)")

    if summary["cpu_accel_par_peak_gflops"]:
        ax.axhline(summary["cpu_accel_par_peak_gflops"], color="#2ca02c", linestyle="-.", linewidth=1.2,
                   label=f"CPU Accelerate Par Peak ({summary['cpu_accel_par_peak_gflops']:.0f} GFLOP/s)")

    def scatter_points(rows: list[dict[str, str]], marker: str, color: str, label: str, annotate: bool = True) -> None:
        xs, ys, tags = [], [], []
        for r in rows:
            ai = to_float(r.get("arithmetic_intensity"))
            gf = to_float(r.get("gflops_median"))
            if ai and gf and ai > 0 and gf > 0:
                xs.append(ai)
                ys.append(gf)
                tags.append(r.get("problem_size", ""))
        if xs:
            ax.loglog(xs, ys, marker, color=color, markersize=6.5, linestyle="none", label=label)
            if annotate:
                for x, y, t in zip(xs, ys, tags):
                    ax.annotate(f"N={t}", (x, y), textcoords="offset points", xytext=(4, 4),
                                fontsize=6.5, color=color)

    cpu_stream_flops = [r for r in cpu_stream if (to_float(r.get("gflops_median")) or 0) > 0]
    scatter_points(cpu_stream_flops, "s", "#1f77b4", "CPU STREAM (scale/add/triad)", annotate=False)

    gpu_stream_flops = [r for r in gpu_stream if (to_float(r.get("gflops_median")) or 0) > 0]
    scatter_points(gpu_stream_flops, "D", "#ff7f0e", "Metal GPU STREAM triad", annotate=False)

    cpu_accel = [r for r in cpu_rows if r.get("kernel") in ("accelerate_sgemm_mt", "accelerate_sgemm")]
    scatter_points(cpu_accel, "^", "#2ca02c", "CPU Accelerate SGEMM")

    gpu_mps32 = [r for r in gpu_rows if r.get("kernel") == "mps_sgemm"]
    scatter_points(gpu_mps32, "o", "#d62728", "Metal MPS FP32 GEMM")

    gpu_mps16 = [r for r in gpu_rows if r.get("kernel") == "mps_hgemm"]
    scatter_points(gpu_mps16, "P", "#9467bd", "Metal MPS FP16 GEMM")

    ax.set_xlabel("Arithmetic Intensity (FLOP / Byte)")
    ax.set_ylabel("Performance (GFLOP/s)")
    ax.set_title(f"Apple M6 Unified Memory Roofline ({tag})")
    ax.grid(True, which="both", linestyle="--", linewidth=0.5, alpha=0.45)
    ax.legend(loc="best", fontsize=7.5)
    fig.tight_layout()
    fig.savefig(out_png)
    plt.close(fig)
    return summary


def build_summary_md(
    tag: str,
    tier_rows: list[dict[str, str]],
    cpu_rows: list[dict[str, str]],
    cpu_jsonl: list[dict[str, Any]],
    gpu_rows: list[dict[str, str]],
    coexec_rows: list[dict[str, str]],
    meta: dict[str, Any] | None,
    roof_summary: dict[str, Any],
    roof_png_name: str,
    cache_png_name: str | None,
    blas_leaked: bool = False,
) -> str:
    lines: list[str] = []
    lines.append(f"# `m6-arch-bench` 분석 요약 (`{tag}`)")
    lines.append("")
    lines.append("> **증거 구분 원칙**: 본 보고서는 실측 수치(CSV/JSON)와 캐시·처리량 지문 기반 **추론**을 분리한다. `sudo powermetrics` 미실행 시 주파수/전력/클러스터 거주율은 `N/A`로 유지한다.")
    lines.append("")

    # 1. Hardware & Hygiene Metadata
    lines.append("## 1. 실행 환경 및 위생 메타데이터")
    lines.append("")
    if meta:
        lines.append(f"- **SoC / OS**: `{meta.get('cpu_brand', 'N/A')}` / macOS `{meta.get('os_version', 'N/A')}`")
        lines.append(f"- **Topology**: `hw.ncpu={meta.get('hw_ncpu', 'N/A')}`, `hw.nperflevels={meta.get('hw_nperflevels', 'N/A')}`, `cacheline={meta.get('hw_cachelinesize', 'N/A')}B`, `tbfreq={meta.get('hw_tbfrequency', 'N/A')}Hz` (`numer/denom={meta.get('timebase_numer')}/{meta.get('timebase_denom')}`)")
        lines.append(f"- **Run ID / Mode / Timestamp**: `{meta.get('run_id', 'N/A')}` / `{meta.get('mode', 'N/A')}` / `{meta.get('timestamp', 'N/A')}`")
        lines.append(f"- **Git**: `commit={fmt_opt(meta.get('git_commit'))}`, `dirty={fmt_opt(meta.get('git_dirty'))}`")
        lines.append(f"- **Power**: `ac_power={fmt_opt(meta.get('ac_power'))}`, `low_power_mode={fmt_opt(meta.get('low_power_mode'))}`")
        ss, se = meta.get("swap_start"), meta.get("swap_end")
        ss_txt = f"{ss['used_mb']:.2f} / {ss['total_mb']:.2f} MB" if ss else "N/A"
        se_txt = f"{se['used_mb']:.2f} / {se['total_mb']:.2f} MB" if se else "N/A"
        lines.append(f"- **Swap (`vm.swapusage`)**: start `{ss_txt}` → end `{se_txt}`")
        lines.append("- **PMU (`freq_mhz` / `power_mw`)**: `N/A` / `N/A`")
        lines.append("")
        lines.append("| Perflevel | Name | Cores | L1I | L1D | L2 | cpusperl2 | sharesl2 |")
        lines.append("| --- | --- | --- | --- | --- | --- | --- | --- |")
        for pl in meta.get("perflevels", []):
            lines.append(
                f"| `{pl['index']}` | `{pl['name']}` | `{pl['physicalcpu']}` | "
                f"{fmt_bytes(pl['l1icachesize'])} | {fmt_bytes(pl['l1dcachesize'])} | "
                f"{fmt_bytes(pl['l2cachesize'])} | `{pl['cpusperl2']}` | `{fmt_opt(pl.get('sharesl2'))}` |"
            )
    else:
        lines.append("- 메타데이터 JSON 없음 (`N/A`)")
    lines.append("")

    # 2. Occupancy-forced tier probing (Exp 1F)
    occ_rows = [r for r in tier_rows if r.get("experiment") == "occupancy_tier_probe"]
    if occ_rows:
        lines.append("## 2. 점유 기반 계층 지문 포착 (`occupancy_tier_probe`, Exp 1F)")
        lines.append("")
        if cache_png_name:
            lines.append(f"- 캐시 계층 곡선 플롯: `{cache_png_name}`")
            lines.append("")
        profiles = sorted({r["bg_profile"] for r in occ_rows}, key=lambda x: ["occ0_ui", "occ2ui_init", "occ2ui_def", "occ2ui_bg", "occ6ui_util"].index(x) if x in ["occ0_ui", "occ2ui_init", "occ2ui_def", "occ2ui_bg", "occ6ui_util"] else 99)
        lines.append("### 2.1 연산 지연시간/처리량")
        lines.append("| Profile | Probe QoS | dep_fp32 (ns) | dep_int (ns) | indep_fp32 (GF/s) | indep_int64 (Gs/s) |")
        lines.append("| --- | --- | --- | --- | --- | --- |")
        for prof in profiles:
            prows = [r for r in occ_rows if r["bg_profile"] == prof]
            qos = prows[0]["qos_req"] if prows else "N/A"
            rm = {r["kernel"]: r for r in prows if r["working_set_bytes"] == "0"}
            def c(k: str) -> str:
                r = rm.get(k)
                return f"{float(r['median']):.3f} (IQR {float(r['iqr']):.3f})" if r and to_float(r["median"]) is not None else "N/A"
            lines.append(f"| `{prof}` | `{qos}` | {c('dep_fp32_fma')} | {c('dep_int_shiftxor')} | {c('indep_fp32_fma')} | {c('indep_int64_alu')} |")
        lines.append("")
        lines.append("### 2.2 캐시 경계 지문 (`ns_per_hop`)")
        check_sizes = [32768, 65536, 81920, 98304, 114688, 131072, 163840, 4*1024*1024, 8*1024*1024, 12*1024*1024, 16*1024*1024, 20*1024*1024, 24*1024*1024, 32*1024*1024]
        lines.append("| Profile | Inferred Tier (Heuristic) | Evidence | " + " | ".join(fmt_bytes(s) for s in check_sizes) + " |")
        lines.append("| --- | --- | --- | " + " | ".join(["---"] * len(check_sizes)) + " |")
        for prof in profiles:
            pts = [(int(r["working_set_bytes"]), float(r["median"])) for r in occ_rows if r["bg_profile"] == prof and r["kernel"] == "ptr_chase_128b" and to_float(r["median"]) is not None]
            label, detail = infer_tier_from_cache(pts)
            pmap = dict(pts)
            svals = [f"{pmap[s]:.2f}" if s in pmap else "N/A" for s in check_sizes]
            lines.append(f"| `{prof}` | {label} | {detail} | " + " | ".join(svals) + " |")
        lines.append("")

    # 2b. Uninterrupted 6-thread parallel S/P/E fingerprint (Exp 1H)
    par_rows = [r for r in tier_rows if r.get("experiment") == "parallel_tier_fingerprint"]
    if par_rows:
        lines.append("### 2.3 동시 6-스레드 무할당 계층 지문 (`parallel_tier_fingerprint`, Exp 1H)")
        lines.append("")
        check_sizes = [32768, 65536, 81920, 98304, 114688, 131072, 163840, 4*1024*1024, 8*1024*1024, 12*1024*1024, 16*1024*1024, 20*1024*1024, 24*1024*1024]
        lines.append("| Thread Label | QoS | indep_fp32 (GF/s) | Inferred Tier | L1/L2 Step | " + " | ".join(fmt_bytes(s) for s in check_sizes) + " |")
        lines.append("| --- | --- | --- | --- | --- | " + " | ".join(["---"] * len(check_sizes)) + " |")
        labels = sorted({r["bg_profile"] for r in par_rows})
        for lbl in labels:
            lrows = [r for r in par_rows if r["bg_profile"] == lbl]
            qos = lrows[0]["qos_req"] if lrows else "N/A"
            gf_r = next((r for r in lrows if r["kernel"] == "indep_fp32_fma"), None)
            gf_s = f"{float(gf_r['median']):.1f}" if gf_r and to_float(gf_r["median"]) is not None else "N/A"
            pts = [(int(r["working_set_bytes"]), float(r["median"])) for r in lrows if r["kernel"] == "ptr_chase_128b" and to_float(r["median"]) is not None]
            tier_lbl, detail = infer_tier_from_cache(pts)
            pmap = dict(pts)
            svals = [f"{pmap[s]:.2f}" if s in pmap else "N/A" for s in check_sizes]
            lines.append(f"| `{lbl}` | `{qos}` | `{gf_s}` | {tier_lbl} | {detail} | " + " | ".join(svals) + " |")
        lines.append("")

    # 3. Base single-thread/sweep/mixed sections if present
    base_st = [r for r in tier_rows if r.get("experiment") in ("single_dep_latency", "single_indep_throughput")]
    if base_st:
        lines.append("## 3. 단일 스레드 QoS 정규화 비교")
        lines.append("")
        qos_order = ["USER_INTERACTIVE", "USER_INITIATED", "DEFAULT", "UTILITY", "BACKGROUND"]
        by_kq = {(r["kernel"], r["qos_req"]): r for r in base_st}
        lines.append("| Kernel | Unit | " + " | ".join(qos_order) + " |")
        lines.append("| --- | --- | " + " | ".join(["---"] * len(qos_order)) + " |")
        for k, unit in [("dep_fp32_fma", "ns_per_op"), ("dep_int_shiftxor", "ns_per_op"), ("indep_fp32_fma", "gflops"), ("indep_int64_alu", "gsteps_per_s")]:
            base_val = to_float(by_kq[(k, "USER_INTERACTIVE")]["median"]) if (k, "USER_INTERACTIVE") in by_kq else None
            cells = []
            for q in qos_order:
                r = by_kq.get((k, q))
                med = to_float(r["median"]) if r else None
                iqr = to_float(r["iqr"]) if r else None
                if med is None:
                    cells.append("N/A")
                elif base_val and base_val > 0:
                    cells.append(f"{med:.3f} (IQR {iqr:.3f}, {med/base_val:.2f}x)")
                else:
                    cells.append(f"{med:.3f} (IQR {iqr:.3f})")
            lines.append(f"| `{k}` | `{unit}` | " + " | ".join(cells) + " |")
        lines.append("")

    # 4. Interference breakdown (Exp 1G)
    bd_rows = [r for r in tier_rows if r.get("experiment") == "interference_breakdown"]
    if bd_rows:
        lines.append("## 4. 간섭 원인 분해 (`interference_breakdown`, Exp 1G — 전경 `USER_INTERACTIVE` 1T)")
        lines.append("")
        bgs = ["bg_none", "bg_p4_compute", "bg_p4_stream", "bg_e6_stream"]
        wss = sorted({int(r["working_set_bytes"]) for r in bd_rows})
        mp = {(r["bg_profile"], int(r["working_set_bytes"])): r for r in bd_rows}
        lines.append("| Working Set | " + " | ".join(bgs) + " |")
        lines.append("| --- | " + " | ".join(["---"] * len(bgs)) + " |")
        for ws in wss:
            base_r = mp.get(("bg_none", ws))
            base_v = to_float(base_r["median"]) if base_r else None
            cells = []
            for bg in bgs:
                r = mp.get((bg, ws))
                v = to_float(r["median"]) if r else None
                if v is None:
                    cells.append("N/A")
                elif bg == "bg_none" or not base_v or base_v == 0:
                    cells.append(f"{v:.2f} ns")
                else:
                    cells.append(f"{v:.2f} ns ({(v - base_v)/base_v*100:+.1f}%)")
            lines.append(f"| `{fmt_bytes(ws)}` | " + " | ".join(cells) + " |")
        lines.append("")

    # 5. Co-execution (Exp 2A-2C)
    if coexec_rows:
        lines.append("## 5. CPU ↔ Metal GPU 통일 메모리 동시 경합 (`coexec`, Exp 2A–2C)")
        lines.append("")
        e2a = [r for r in coexec_rows if r["experiment"] == "dual_stream_bw"]
        if e2a:
            lines.append("### 5.1 동시 Triad 대역폭 (`dual_stream_bw`)")
            lines.append("| CPU Workload | CPU QoS | CPU Threads | GPU Workload | CPU BW (GB/s) | GPU BW (GB/s) | Combined BW (GB/s) |")
            lines.append("| --- | --- | --- | --- | --- | --- | --- |")
            for r in e2a:
                cm = f"{float(r['cpu_median']):.2f} (IQR {float(r['cpu_iqr']):.2f})" if to_float(r["cpu_median"]) is not None else "N/A"
                gm = f"{float(r['gpu_median']):.2f} (IQR {float(r['gpu_iqr']):.2f})" if to_float(r["gpu_median"]) is not None else "N/A"
                cb = f"{float(r['combined_bw_gbps']):.2f}" if to_float(r["combined_bw_gbps"]) is not None else "N/A"
                lines.append(f"| `{r['cpu_workload']}` | `{r['cpu_qos']}` | `{r['cpu_threads']}` | `{r['gpu_workload']}` | {cm} | {gm} | {cb} |")
            lines.append("")
        e2b = [r for r in coexec_rows if r["experiment"] == "gpu_bg_vs_cpu_fg"]
        if e2b:
            lines.append("### 5.2 GPU 배경 부하 vs 전경 CPU (`gpu_bg_vs_cpu_fg`)")
            g_bgs = ["none", "gpu_stream_triad", "mps_sgemm_fp32"]
            victims = ["dep_fp32_fma", "indep_fp32_fma", "chase_4mb", "chase_16mb", "chase_32mb"]
            mp2b = {(r["cpu_workload"], r["gpu_workload"]): r for r in e2b}
            lines.append("| CPU Victim | Unit | " + " | ".join(g_bgs) + " |")
            lines.append("| --- | --- | " + " | ".join(["---"] * len(g_bgs)) + " |")
            for vk in victims:
                br = mp2b.get((vk, "none"))
                bv = to_float(br["cpu_median"]) if br else None
                unit = br["cpu_unit"] if br else "N/A"
                cells = []
                for gb in g_bgs:
                    r = mp2b.get((vk, gb))
                    v = to_float(r["cpu_median"]) if r else None
                    if v is None:
                        cells.append("N/A")
                    elif gb == "none" or not bv or bv == 0:
                        cells.append(f"{v:.2f}")
                    else:
                        cells.append(f"{v:.2f} ({(v-bv)/bv*100:+.1f}%)")
                lines.append(f"| `{vk}` | `{unit}` | " + " | ".join(cells) + " |")
            lines.append("")
        e2c = [r for r in coexec_rows if r["experiment"] == "cpu_bg_vs_gpu_gemm"]
        if e2c:
            lines.append("### 5.3 CPU 메모리 스트리밍 vs GPU `MPSMatrixMultiplication` (`cpu_bg_vs_gpu_gemm`)")
            c_bgs = ["none", "cpu_stream_ui_2t", "cpu_stream_ui_6t", "cpu_stream_bg_6t"]
            ns = sorted({int(r["problem_size"]) for r in e2c})
            mp2c = {(int(r["problem_size"]), r["cpu_workload"]): r for r in e2c}
            lines.append("| GEMM N | " + " | ".join(c_bgs) + " |")
            lines.append("| --- | " + " | ".join(["---"] * len(c_bgs)) + " |")
            for n in ns:
                br = mp2c.get((n, "none"))
                bv = to_float(br["gpu_median"]) if br else None
                cells = []
                for cb in c_bgs:
                    r = mp2c.get((n, cb))
                    v = to_float(r["gpu_median"]) if r else None
                    if v is None:
                        cells.append("N/A")
                    elif cb == "none" or not bv or bv == 0:
                        cells.append(f"{v:.1f} GF/s")
                    else:
                        cells.append(f"{v:.1f} GF/s ({(v-bv)/bv*100:+.1f}%)")
                lines.append(f"| `{n}` | " + " | ".join(cells) + " |")
            lines.append("")

    # 6. Accelerate Scaling & Roofline Summary
    def fmt_metric(key: str, unit: str) -> str:
        val = roof_summary.get(key)
        return f"{val:.2f} {unit}" if val is not None else "N/A"

    lines.append("## 6. 통일 메모리 Roofline & Accelerate/GPU 피크 (Exp 3A–3B)")
    lines.append("")
    lines.append(f"- Roofline 플롯: `{roof_png_name}`")
    lines.append(f"- CPU STREAM 최대: `{fmt_metric('cpu_bw_gbps', 'GB/s')}` / Metal GPU STREAM 최대: `{fmt_metric('gpu_bw_gbps', 'GB/s')}`")
    lines.append(f"- CPU NEON FP32 피크 (동적 분배, 24-스트림): `{fmt_metric('cpu_neon_peak_gflops', 'GFLOP/s')}` / 고정 작업량 (12-스트림, 가장 느린 코어에 묶인 하한): `{fmt_metric('cpu_neon_fixed_gflops', 'GFLOP/s')}`")
    lines.append(f"- CPU Accelerate MT SGEMM 최대: `{fmt_metric('cpu_accel_peak_gflops', 'GFLOP/s')}` / Parallel SGEMM 최대: `{fmt_metric('cpu_accel_par_peak_gflops', 'GFLOP/s')}`")
    lines.append(f"- Metal GPU `gpu_fp32_fma_peak`: `{fmt_metric('gpu_fp32_fma_peak_gflops', 'GFLOP/s')}` / `gpu_fp16_fma_peak`: `{fmt_metric('gpu_fp16_fma_peak_gflops', 'GFLOP/s')}`")
    lines.append(f"- Metal GPU `mps_sgemm` (FP32) 최대: `{fmt_metric('gpu_mps_fp32_peak_gflops', 'GFLOP/s')}` / `mps_hgemm` (FP16) 최대: `{fmt_metric('gpu_mps_fp16_peak_gflops', 'GFLOP/s')}`")
    lines.append("")

    # Accelerate scaling table from JSONL (includes eff_cpu_threads)
    acc_objs = [o for o in cpu_jsonl if o.get("kernel", "").startswith("accelerate_sgemm_")]
    if acc_objs:
        lines.append("### 6.1 Accelerate (`cblas_sgemm`) 스레딩·계층·병렬 스케일링")
        if blas_leaked:
            lines.append("")
            lines.append("> **무효 행 주의**: 이 실행은 `BLASSetThreading`을 메인 스레드에만 적용해 `accelerate_sgemm_st`/`accelerate_sgemm_parallel`이 실제로는 멀티스레드로 동작했다. `_st`의 원본 `eff_cpu_threads=1.0`은 측정값이 아닌 상수라 `N/A`로 표기한다. 유효한 값은 `roofline_cpu_audit_r1~r3`를 사용한다.")
            lines.append("")
        lines.append("| Kernel | Profile/QoS | Threads | N | Time Med (ms) | GFLOP/s Med | GFLOP/s IQR | eff_cpu_threads |")
        lines.append("| --- | --- | --- | --- | --- | --- | --- | --- |")
        for o in acc_objs:
            eff = f"{o['eff_cpu_threads']:.2f}" if o.get("eff_cpu_threads") is not None else "N/A"
            if blas_leaked and o["kernel"] == "accelerate_sgemm_st":
                eff = "N/A"
            lines.append(
                f"| `{o['kernel']}` | `{o['qos']}` | `{o['threads']}` | `{o['problem_size']}` | "
                f"`{o['time_median_ms']:.3f}` | `{o['gflops_median']:.1f}` | `{o['gflops_iqr']:.1f}` | `{eff}` |"
            )
        lines.append("")

    if cpu_rows or gpu_rows:
        lines.append("### 6.2 전체 Roofline 테이블")
        lines.append("| Backend | Kernel | Timer/QoS | Threads | Problem Size | AI (FLOP/B) | Time Med (ms) | BW Med (GB/s) | GFLOP/s Med | freq_mhz | power_mw |")
        lines.append("| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |")
        for r in cpu_rows + gpu_rows:
            lines.append(
                f"| `{r['backend']}` | `{r['kernel']}` | `{r['qos']}` | `{r['threads']}` | "
                f"`{r['problem_size']}` | `{r['arithmetic_intensity']}` | `{r['time_median_ms']}` | "
                f"`{r['bandwidth_median_gbps']}` | `{r['gflops_median']}` | "
                f"`{fmt_opt(r.get('freq_mhz'))}` | `{fmt_opt(r.get('power_mw'))}` |"
            )
        lines.append("")

    lines.append("## 7. 미검증 / 한계 항목")
    lines.append("")
    lines.append("- 실제 클러스터 거주율, 클럭 주파수(MHz), 소비 전력(mW)은 `sudo powermetrics` 미실행으로 **미측정(`N/A`)**이다.")
    lines.append("- STREAM 대역폭은 명목 트래픽 기준이며 Write-Allocate 및 SLC 적중률 보정이 포함되지 않았다.")
    lines.append("- 장시간 열 스로틀링 곡선 및 다중 프로세스 재시작 간 분산(CV)은 별도 반복 실험 전까지 미검증이다.")
    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description="Analyze m6-arch-bench outputs")
    parser.add_argument("--results-dir", default="results")
    parser.add_argument("--tag", default="smoke")
    parser.add_argument("--out-dir", default=None)
    args = parser.parse_args()

    res_dir = Path(args.results_dir)
    out_dir = Path(args.out_dir) if args.out_dir else res_dir
    out_dir.mkdir(parents=True, exist_ok=True)

    tier_rows = load_csv(res_dir / f"cpu_tiers_{args.tag}.csv")
    cpu_rows = load_csv(res_dir / f"roofline_cpu_{args.tag}.csv")
    cpu_jsonl = load_jsonl(res_dir / f"roofline_cpu_{args.tag}.jsonl")
    gpu_rows = load_csv(res_dir / f"roofline_gpu_{args.tag}.csv")
    coexec_rows = load_csv(res_dir / f"coexec_{args.tag}.csv")
    meta = (
        load_json(res_dir / f"cpu_tiers_{args.tag}_meta.json")
        or load_json(res_dir / f"roofline_cpu_{args.tag}_meta.json")
        or load_json(res_dir / f"roofline_gpu_{args.tag}_meta.json")
        or load_json(res_dir / f"coexec_{args.tag}_meta.json")
    )

    blas_leaked = parallel_blas_leaked(cpu_jsonl)
    out_png = out_dir / f"roofline_{args.tag}.png"
    roof_summary = generate_roofline_plot(cpu_rows, gpu_rows, out_png, args.tag, blas_leaked)

    cache_png = out_dir / f"cache_tiers_{args.tag}.png"
    has_cache_png = generate_cache_tiers_plot(tier_rows, cache_png, args.tag)

    md_text = build_summary_md(
        args.tag, tier_rows, cpu_rows, cpu_jsonl, gpu_rows, coexec_rows,
        meta, roof_summary, out_png.name, cache_png.name if has_cache_png else None, blas_leaked
    )
    out_md = out_dir / f"summary_{args.tag}.md"
    out_md.write_text(md_text, encoding="utf-8")
    extra = f" and {cache_png}" if has_cache_png else ""
    print(f"[analyze] wrote {out_md}, {out_png}{extra}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
