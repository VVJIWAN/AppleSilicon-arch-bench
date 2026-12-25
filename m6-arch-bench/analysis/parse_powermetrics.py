#!/usr/bin/env python3
"""Parser & validator for `sudo powermetrics --samplers cpu_power,gpu_power -f plist`.

Supports Apple Silicon M6 (`E-Cluster` + unified `PS-Cluster` + `gpu`) telemetry,
auto-detects Hz vs MHz units (M6 reports `gpu.freq_hz` directly in MHz), computes all
report figures dynamically (no hardcoded run literals), leaves missing metrics as
JSON `null` / plot `NaN` (never `0`), and never emits `kern_bootargs`.
"""

from __future__ import annotations

import argparse
import csv
import datetime
import json
import math
import plistlib
from pathlib import Path
from typing import Any


FULL_MODE_RUNS = 20  # --full: 5 warmup + 15 measured repetitions


def parse_plist_stream(raw: bytes) -> list[dict[str, Any]]:
    chunks = [c.strip() for c in raw.split(b"\x00") if c.strip()]
    docs: list[dict[str, Any]] = []
    for chunk in chunks:
        try:
            obj = plistlib.loads(chunk)
            if isinstance(obj, dict):
                docs.append(obj)
        except Exception:
            continue
    return docs


def normalize_to_mhz(val: Any) -> float | None:
    if not isinstance(val, (int, float)) or not math.isfinite(float(val)):
        return None
    f = float(val)
    if f <= 0:
        return 0.0
    # CPU reports Hz (~1e9-5e9); Apple M6 GPU reports freq_hz directly in MHz (~502-1735).
    return (f / 1e6) if f > 1e6 else f


def parse_ts_epoch(val: Any) -> float | None:
    if isinstance(val, datetime.datetime):
        if val.tzinfo is None:
            val = val.replace(tzinfo=datetime.timezone.utc)
        return val.timestamp()
    return None


def summarize_samples(docs: list[dict[str, Any]]) -> dict[str, Any]:
    if not docs:
        return {
            "hw_model": None,
            "samples": 0,
            "duration_sec": None,
            "cpu_power_mw": None,
            "gpu_power_mw": None,
            "ane_power_mw": None,
            "combined_power_mw": None,
            "peak_cpu_power_mw": None,
            "peak_gpu_power_mw": None,
            "peak_ane_power_mw": None,
            "peak_combined_power_mw": None,
            "clusters": {},
            "gpu": None,
            "ps_exclusive_activation": None,
            "note": "No valid powermetrics plist samples found.",
        }

    def avg_or_none(vals: list[float]) -> float | None:
        return (sum(vals) / len(vals)) if vals else None

    def max_or_none(vals: list[float]) -> float | None:
        return max(vals) if vals else None

    hw_model = docs[0].get("hw_model")
    ts_list = [t for t in (parse_ts_epoch(d.get("timestamp")) for d in docs) if t is not None]
    duration_sec = (max(ts_list) - min(ts_list)) if len(ts_list) >= 2 else None

    cpu_powers: list[float] = []
    gpu_powers: list[float] = []
    ane_powers: list[float] = []
    comb_powers: list[float] = []

    gpu_active_freqs_mhz: list[float] = []
    gpu_all_freqs_mhz: list[float] = []
    gpu_active_pcts: list[float] = []
    gpu_dvfm_states: list[float] = []

    cluster_stats: dict[str, dict[str, Any]] = {}
    ps_1c_counts: dict[str, int] = {}
    ps_clean_1c_counts: dict[str, int] = {}
    ps_2c_pairs: dict[str, int] = {}
    ps_1c_powers_mw: list[float] = []
    ps_clean_1c_powers_mw: list[float] = []
    ps_clean_1c_freqs_mhz: list[float] = []

    for d in docs:
        proc = d.get("processor")
        if isinstance(proc, dict):
            if isinstance(proc.get("cpu_power"), (int, float)):
                cpu_powers.append(float(proc["cpu_power"]))
            if isinstance(proc.get("gpu_power"), (int, float)):
                gpu_powers.append(float(proc["gpu_power"]))
            if isinstance(proc.get("ane_power"), (int, float)):
                ane_powers.append(float(proc["ane_power"]))
            if isinstance(proc.get("combined_power"), (int, float)):
                comb_powers.append(float(proc["combined_power"]))

            clusters = proc.get("clusters")
            if isinstance(clusters, list):
                ps_active_ids: list[int] = []
                ps_other_acts: list[tuple[int, float]] = []
                ps_freq_cur: float | None = None
                e_active_ids: list[int] = []
                for cl in clusters:
                    if not isinstance(cl, dict):
                        continue
                    name = str(cl.get("name", "unknown"))
                    entry = cluster_stats.setdefault(
                        name,
                        {"freq_mhz": [], "active_pct": [], "cpu_ids": set(), "dvfm_mhz": []},
                    )
                    fm = normalize_to_mhz(cl.get("freq_hz"))
                    if fm is not None:
                        entry["freq_mhz"].append(fm)
                        if name == "PS-Cluster":
                            ps_freq_cur = fm
                    if isinstance(cl.get("idle_ratio"), (int, float)):
                        entry["active_pct"].append((1.0 - float(cl["idle_ratio"])) * 100.0)
                    if not entry["dvfm_mhz"] and isinstance(cl.get("dvfm_states"), list):
                        entry["dvfm_mhz"] = [
                            float(s["freq"])
                            for s in cl["dvfm_states"]
                            if isinstance(s, dict) and isinstance(s.get("freq"), (int, float))
                        ]
                    for c in cl.get("cpus", []) if isinstance(cl.get("cpus"), list) else []:
                        if isinstance(c, dict) and isinstance(c.get("cpu"), int):
                            cid = c["cpu"]
                            entry["cpu_ids"].add(cid)
                            ir = c.get("idle_ratio")
                            if isinstance(ir, (int, float)):
                                act = 1.0 - float(ir)
                                if name == "PS-Cluster":
                                    ps_other_acts.append((cid, act))
                                    if act > 0.70:
                                        ps_active_ids.append(cid)
                                elif name == "E-Cluster" and act > 0.50:
                                    e_active_ids.append(cid)

                if len(ps_active_ids) == 1 and len(e_active_ids) == 0:
                    sole_id = ps_active_ids[0]
                    k = str(sole_id)
                    ps_1c_counts[k] = ps_1c_counts.get(k, 0) + 1
                    if isinstance(proc.get("cpu_power"), (int, float)):
                        ps_1c_powers_mw.append(float(proc["cpu_power"]))
                    # Strict isolated 1-core filter: all other PS cores < 0.20 active
                    others_quiet = all(act < 0.20 for cid, act in ps_other_acts if cid != sole_id)
                    if others_quiet:
                        ps_clean_1c_counts[k] = ps_clean_1c_counts.get(k, 0) + 1
                        if isinstance(proc.get("cpu_power"), (int, float)):
                            ps_clean_1c_powers_mw.append(float(proc["cpu_power"]))
                        if ps_freq_cur is not None:
                            ps_clean_1c_freqs_mhz.append(ps_freq_cur)
                elif len(ps_active_ids) == 2 and len(e_active_ids) == 0:
                    pair = ",".join(str(x) for x in sorted(ps_active_ids))
                    ps_2c_pairs[pair] = ps_2c_pairs.get(pair, 0) + 1

        gpu = d.get("gpu")
        if isinstance(gpu, dict):
            gfm = normalize_to_mhz(gpu.get("freq_hz"))
            if gfm is not None:
                gpu_all_freqs_mhz.append(gfm)
            ir = gpu.get("idle_ratio")
            if isinstance(ir, (int, float)):
                act_pct = (1.0 - float(ir)) * 100.0
                gpu_active_pcts.append(act_pct)
                if act_pct > 10.0 and gfm is not None:
                    gpu_active_freqs_mhz.append(gfm)
            if not gpu_dvfm_states and isinstance(gpu.get("dvfm_states"), list):
                gpu_dvfm_states = [
                    float(s["freq"])
                    for s in gpu["dvfm_states"]
                    if isinstance(s, dict) and isinstance(s.get("freq"), (int, float))
                ]

    out_clusters: dict[str, dict[str, Any]] = {}
    for name, entry in sorted(cluster_stats.items()):
        dvfm = entry["dvfm_mhz"]
        out_clusters[name] = {
            "cpu_ids": sorted(entry["cpu_ids"]) if entry["cpu_ids"] else None,
            "dvfm_min_mhz": min(dvfm) if dvfm else None,
            "dvfm_max_mhz": max(dvfm) if dvfm else None,
            "avg_freq_mhz": avg_or_none(entry["freq_mhz"]),
            "peak_freq_mhz": max_or_none(entry["freq_mhz"]),
            "avg_active_pct": avg_or_none(entry["active_pct"]),
            "peak_active_pct": max_or_none(entry["active_pct"]),
        }

    gpu_summary = None
    if gpu_all_freqs_mhz or gpu_active_pcts:
        gpu_summary = {
            "dvfm_min_mhz": min(gpu_dvfm_states) if gpu_dvfm_states else None,
            "dvfm_max_mhz": max(gpu_dvfm_states) if gpu_dvfm_states else None,
            "avg_active_freq_mhz": avg_or_none(gpu_active_freqs_mhz),
            "peak_freq_mhz": max_or_none(gpu_all_freqs_mhz),
            "avg_active_pct": avg_or_none(gpu_active_pcts),
            "peak_active_pct": max_or_none(gpu_active_pcts),
        }

    ps_excl = None
    if ps_1c_counts or ps_2c_pairs:
        ps_excl = {
            "single_core_active_counts_e_idle": ps_1c_counts,
            "clean_single_core_counts_others_lt20pct": ps_clean_1c_counts,
            "clean_single_core_avg_cpu_power_mw": avg_or_none(ps_clean_1c_powers_mw),
            "clean_single_core_avg_ps_freq_mhz": avg_or_none(ps_clean_1c_freqs_mhz),
            "two_core_active_pairs_e_idle": ps_2c_pairs,
            "single_core_avg_cpu_power_mw": avg_or_none(ps_1c_powers_mw),
        }

    return {
        "hw_model": hw_model,
        "samples": len(docs),
        "duration_sec": duration_sec,
        "cpu_power_mw": avg_or_none(cpu_powers),
        "gpu_power_mw": avg_or_none(gpu_powers),
        "ane_power_mw": avg_or_none(ane_powers),
        "combined_power_mw": avg_or_none(comb_powers),
        "peak_cpu_power_mw": max_or_none(cpu_powers),
        "peak_gpu_power_mw": max_or_none(gpu_powers),
        "peak_ane_power_mw": max_or_none(ane_powers),
        "peak_combined_power_mw": max_or_none(comb_powers),
        "clusters": out_clusters,
        "gpu": gpu_summary,
        "ps_exclusive_activation": ps_excl,
    }


def write_timeline_plot(docs: list[dict[str, Any]], out_png: Path) -> None:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    t0 = parse_ts_epoch(docs[0].get("timestamp"))
    ts, cpu_w, gpu_w, comb_w = [], [], [], []
    ps_mhz, e_mhz, g_mhz = [], [], []
    s_act, p_act, e_act = [], [], []
    nan = float("nan")

    for i, d in enumerate(docs):
        ti = parse_ts_epoch(d.get("timestamp"))
        ts.append((ti - t0) if (ti is not None and t0 is not None) else i * 0.5)
        proc = d.get("processor") if isinstance(d.get("processor"), dict) else {}
        cp = proc.get("cpu_power")
        gp = proc.get("gpu_power")
        tp = proc.get("combined_power")
        cpu_w.append(float(cp) / 1000.0 if isinstance(cp, (int, float)) else nan)
        gpu_w.append(float(gp) / 1000.0 if isinstance(gp, (int, float)) else nan)
        comb_w.append(float(tp) / 1000.0 if isinstance(tp, (int, float)) else nan)

        ps_f, e_f = nan, nan
        sa, pa, ea = nan, nan, nan
        for cl in proc.get("clusters", []) if isinstance(proc.get("clusters"), list) else []:
            if not isinstance(cl, dict):
                continue
            name = cl.get("name")
            if name == "PS-Cluster":
                fm = normalize_to_mhz(cl.get("freq_hz"))
                ps_f = fm if fm is not None else nan
                s_sum, p_sum = 0.0, 0.0
                s_seen, p_seen = False, False
                for c in cl.get("cpus", []) if isinstance(cl.get("cpus"), list) else []:
                    if not isinstance(c, dict) or not isinstance(c.get("idle_ratio"), (int, float)):
                        continue
                    a = max(0.0, 1.0 - float(c["idle_ratio"]))
                    if c.get("cpu") in (6, 7):
                        s_sum += a; s_seen = True
                    else:
                        p_sum += a; p_seen = True
                if s_seen:
                    sa = s_sum
                if p_seen:
                    pa = p_sum
            elif name == "E-Cluster":
                fm = normalize_to_mhz(cl.get("freq_hz"))
                e_f = fm if fm is not None else nan
                e_sum, e_seen = 0.0, False
                for c in cl.get("cpus", []) if isinstance(cl.get("cpus"), list) else []:
                    if not isinstance(c, dict) or not isinstance(c.get("idle_ratio"), (int, float)):
                        continue
                    e_sum += max(0.0, 1.0 - float(c["idle_ratio"]))
                    e_seen = True
                if e_seen:
                    ea = e_sum
        ps_mhz.append(ps_f)
        e_mhz.append(e_f)
        gpu = d.get("gpu") if isinstance(d.get("gpu"), dict) else {}
        gfm = normalize_to_mhz(gpu.get("freq_hz"))
        g_mhz.append(gfm if gfm is not None else nan)
        s_act.append(sa)
        p_act.append(pa)
        e_act.append(ea)

    fig, (ax1, ax2, ax3) = plt.subplots(3, 1, figsize=(10.2, 7.6), dpi=150, sharex=True)
    ax1.plot(ts, comb_w, color="#222222", linewidth=1.3, alpha=0.85, label="Combined (CPU+GPU+ANE)")
    ax1.plot(ts, cpu_w, color="#1f77b4", linewidth=1.3, label="CPU Power")
    ax1.plot(ts, gpu_w, color="#d62728", linewidth=1.3, label="GPU Power")
    ax1.set_ylabel("Power (W)")
    hw = docs[0].get("hw_model") or "Apple Silicon"
    ax1.set_title(f"{hw} Hardware Telemetry During Full Benchmark Suite (powermetrics 500ms)")
    ax1.grid(True, linestyle="--", linewidth=0.5, alpha=0.4)
    ax1.legend(loc="upper left", fontsize=8, ncol=3)

    ax2.plot(ts, ps_mhz, color="#1f77b4", linewidth=1.2, label="PS-Cluster (cpu 6-11)")
    ax2.plot(ts, e_mhz, color="#9467bd", linewidth=1.2, label="E-Cluster (cpu 0-5)")
    ax2.plot(ts, g_mhz, color="#d62728", linewidth=1.2, label="GPU")
    ax2.set_ylabel("Clock (MHz)")
    ax2.grid(True, linestyle="--", linewidth=0.5, alpha=0.4)
    ax2.legend(loc="upper left", fontsize=8, ncol=3)

    ax3.plot(ts, s_act, color="#1f77b4", linewidth=1.3, label="Super cores active (cpu 6-7, max 2)")
    ax3.plot(ts, p_act, color="#2ca02c", linewidth=1.3, label="Perf cores active (cpu 8-11, max 4)")
    ax3.plot(ts, e_act, color="#9467bd", linewidth=1.3, label="Eff cores active (cpu 0-5, max 6)")
    ax3.set_xlabel("Elapsed Time (seconds)")
    ax3.set_ylabel("Active Cores")
    ax3.set_ylim(-0.2, 6.4)
    ax3.grid(True, linestyle="--", linewidth=0.5, alpha=0.4)
    ax3.legend(loc="upper left", fontsize=8, ncol=3)

    fig.tight_layout()
    fig.savefig(out_png)
    plt.close(fig)


def load_csv_val(path: Path, col: str, **conds: str) -> float | None:
    if not path.exists():
        return None
    with path.open("r", encoding="utf-8", newline="") as f:
        for r in csv.DictReader(f):
            if all(r.get(k) == v for k, v in conds.items()):
                try:
                    return float(r[col])
                except (KeyError, ValueError):
                    return None
    return None


def fmt_num(v: float | None, fmt: str = ".1f", suffix: str = "") -> str:
    return f"{v:{fmt}}{suffix}" if (v is not None and math.isfinite(v)) else "N/A"


def write_validation_md(
    summary: dict[str, Any],
    results_dir: Path | None,
    tag: str | None,
    plot_name: str | None,
    out_md: Path,
) -> None:
    lines: list[str] = []
    hw = summary.get("hw_model") or "N/A"
    lines.append(f"# Apple M6 (`{hw}`) `powermetrics` 하드웨어 Ground-Truth 검증 (`{tag or 'pm'}`)")
    lines.append("")
    dur_s = fmt_num(summary.get("duration_sec"), ".1f", " s")
    lines.append(f"- **샘플 수 / 수집 구간**: `{summary['samples']}` samples (약 `{dur_s}`)")
    if plot_name:
        lines.append(f"- **시계열 플롯**: `{plot_name}`")
    lines.append("- **보안/위생**: 원본 `.plist`는 `.gitignore`로 제외, `kern_bootargs` 미포함.")
    lines.append("")

    lines.append("## 1. 클러스터 및 GPU DVFM / 전력 실측 요약")
    lines.append("")
    lines.append("| Domain | CPU IDs | DVFM Range (MHz) | Avg / Peak Freq (MHz) | Avg / Peak Active | Avg / Peak Power (W) |")
    lines.append("| --- | --- | --- | --- | --- | --- |")
    all_ids: list[int] = []
    all_dvfm_min: list[float] = []
    all_dvfm_max: list[float] = []
    for cname, ci in summary.get("clusters", {}).items():
        ids = ci.get("cpu_ids")
        if ids:
            all_ids.extend(ids)
        if ci.get("dvfm_min_mhz") is not None:
            all_dvfm_min.append(ci["dvfm_min_mhz"])
        if ci.get("dvfm_max_mhz") is not None:
            all_dvfm_max.append(ci["dvfm_max_mhz"])
        id_s = f"`{ids[0]}..{ids[-1]}` ({len(ids)}C)" if ids else "N/A"
        dvfm_s = f"`{ci['dvfm_min_mhz']:.0f} – {ci['dvfm_max_mhz']:.0f}`" if (ci.get("dvfm_min_mhz") is not None and ci.get("dvfm_max_mhz") is not None) else "N/A"
        lines.append(
            f"| `{cname}` | {id_s} | {dvfm_s} | "
            f"`{fmt_num(ci.get('avg_freq_mhz'))} / {fmt_num(ci.get('peak_freq_mhz'))}` | "
            f"`{fmt_num(ci.get('avg_active_pct'), '.1f', '%')} / {fmt_num(ci.get('peak_active_pct'), '.1f', '%')}` | *(전체 CPU 합산 아래 표기)* |"
        )
    g = summary.get("gpu")
    if g:
        gdvfm = f"`{g['dvfm_min_mhz']:.0f} – {g['dvfm_max_mhz']:.0f}`" if (g.get("dvfm_min_mhz") is not None and g.get("dvfm_max_mhz") is not None) else "N/A"
        g_avg_w = (summary["gpu_power_mw"] / 1000.0) if summary.get("gpu_power_mw") is not None else None
        g_pk_w = (summary["peak_gpu_power_mw"] / 1000.0) if summary.get("peak_gpu_power_mw") is not None else None
        lines.append(
            f"| `Metal GPU` | `GPU` | {gdvfm} | "
            f"`{fmt_num(g.get('avg_active_freq_mhz'))} / {fmt_num(g.get('peak_freq_mhz'))}` *(활성>10%)* | "
            f"`{fmt_num(g.get('avg_active_pct'), '.1f', '%')} / {fmt_num(g.get('peak_active_pct'), '.1f', '%')}` | "
            f"`{fmt_num(g_avg_w, '.2f')} / {fmt_num(g_pk_w, '.2f')} W` |"
        )
    c_id_s = f"`{min(all_ids)}..{max(all_ids)}` ({len(set(all_ids))}C)" if all_ids else "N/A"
    c_dvfm_s = f"`{min(all_dvfm_min):.0f} – {max(all_dvfm_max):.0f}`" if (all_dvfm_min and all_dvfm_max) else "N/A"
    c_avg_w = (summary["cpu_power_mw"] / 1000.0) if summary.get("cpu_power_mw") is not None else None
    c_pk_w = (summary["peak_cpu_power_mw"] / 1000.0) if summary.get("peak_cpu_power_mw") is not None else None
    a_avg_w = (summary["ane_power_mw"] / 1000.0) if summary.get("ane_power_mw") is not None else None
    a_pk_w = (summary["peak_ane_power_mw"] / 1000.0) if summary.get("peak_ane_power_mw") is not None else None
    t_avg_w = (summary["combined_power_mw"] / 1000.0) if summary.get("combined_power_mw") is not None else None
    t_pk_w = (summary["peak_combined_power_mw"] / 1000.0) if summary.get("peak_combined_power_mw") is not None else None
    lines.append(f"| `CPU Total` | {c_id_s} | {c_dvfm_s} | `N/A` | `N/A` | `{fmt_num(c_avg_w, '.2f')} / {fmt_num(c_pk_w, '.2f')} W` |")
    lines.append(f"| `ANE` | `ANE` | `N/A` | `N/A` | `N/A` | `{fmt_num(a_avg_w, '.3f')} / {fmt_num(a_pk_w, '.3f')} W` |")
    lines.append(f"| **`Combined (CPU+GPU+ANE)`** | `합산` | `N/A` | `N/A` | `N/A` | **`{fmt_num(t_avg_w, '.2f')} / {fmt_num(t_pk_w, '.2f')} W`** |")
    lines.append("")

    lines.append("> `combined_power`는 CPU+GPU+ANE 도메인의 합이며 DRAM 등을 포함한 패키지 전력이 아니다.")
    lines.append("")

    ps_ex = summary.get("ps_exclusive_activation")
    if ps_ex:
        c_raw = ps_ex.get("single_core_active_counts_e_idle", {})
        c_clean = ps_ex.get("clean_single_core_counts_others_lt20pct", {})
        p2 = ps_ex.get("two_core_active_pairs_e_idle", {})
        n_clean = sum(c_clean.values())
        clean_detail = ", ".join(f"`cpu {k}`: {v}건" for k, v in sorted(c_clean.items(), key=lambda x: int(x[0])))
        raw_detail = ", ".join(f"`cpu {k}`: {v}건" for k, v in sorted(c_raw.items(), key=lambda x: int(x[0])))
        p2_detail = ", ".join(f"`({k})`: {v}건" for k, v in sorted(p2.items()))
        clean_pw = (ps_ex["clean_single_core_avg_cpu_power_mw"] / 1000.0) if ps_ex.get("clean_single_core_avg_cpu_power_mw") is not None else None
        clean_fm = ps_ex.get("clean_single_core_avg_ps_freq_mhz")
        sum_pk = (c_pk_w + g_pk_w) if (c_pk_w is not None and g_pk_w is not None) else None

        lines.append("## 2. 비특권 추론 vs 하드웨어 Ground-Truth 대조")
        lines.append("")
        lines.append("| 비특권 추론 (No-sudo) | `powermetrics` 실측 검증 결과 | 판정 |")
        lines.append("| --- | --- | --- |")
        lines.append(
            f"| 단일 스레드 `USER_INTERACTIVE` / 유휴 `BACKGROUND`가 상위 2C 계층에 배치 | "
            f"다른 PS 코어 활성 `<20%`인 순수 1C 표본 **{n_clean}건** ({clean_detail}; 전체 E 유휴 1C 필터 {sum(c_raw.values())}건: {raw_detail}), "
            f"2C 쌍 ({p2_detail}), 순수 1C 평균 `{fmt_num(clean_pw, '.2f')} W` @ `{fmt_num(clean_fm, '.1f')} MHz` | **일치 (단, 표본 경계 전이 제외 기준 명시)** |"
        )
        ps_info = summary.get("clusters", {}).get("PS-Cluster", {})
        ec_info = summary.get("clusters", {}).get("E-Cluster", {})
        lines.append(
            "| `Super`+`Performance` 6코어와 `Efficiency` 6코어의 상이한 전력·클럭 계층 | "
            f"`PS-Cluster` (`cpu {ps_info.get('cpu_ids', 'N/A')}`, `{fmt_num(ps_info.get('dvfm_min_mhz'), '.0f')}–{fmt_num(ps_info.get('dvfm_max_mhz'), '.0f')} MHz`) + "
            f"`E-Cluster` (`cpu {ec_info.get('cpu_ids', 'N/A')}`, `{fmt_num(ec_info.get('dvfm_min_mhz'), '.0f')}–{fmt_num(ec_info.get('dvfm_max_mhz'), '.0f')} MHz`) | **신규 구조 확인** |"
        )
        lines.append(
            "| 동시 CPU+GPU 실행 시 도메인 간 전력 재분배 가능성 | "
            f"피크 도메인 합(`CPU {fmt_num(c_pk_w, '.2f')} W + GPU {fmt_num(g_pk_w, '.2f')} W = {fmt_num(sum_pk, '.2f')} W`) 대비 "
            f"본 수집 구간 `combined_power` 최댓값은 **`{fmt_num(t_pk_w, '.2f')} W`** (관측 하한; `thermal_v3` 구간의 직접 전력 로그는 미수집) | **부분 관측 (상한 단정 불가)** |"
        )
        lines.append("")

    if results_dir and tag:
        rcpu = results_dir / f"roofline_cpu_{tag}.csv"
        rgpu = results_dir / f"roofline_gpu_{tag}.csv"
        lines.append("## 3. 처리량과 전력 표본의 시간 해상도 (GF/s/W 산출 불가)")
        lines.append("")
        lines.append("> 도메인 피크 전력은 500 ms 평균들의 최댓값이라, 더 짧게 실행된 커널의 전력 상한이 아니다. "
                     "500 ms 창 하나가 커널 실행 안에 완전히 들어간다고 보장되려면 1000 ms 이상 연속 실행이 필요하므로, 그보다 짧은 커널의 GF/s/W는 `N/A`로 둔다.")
        lines.append("")
        lines.append("| Workload | Throughput | 총 실행 시간 (중앙값 x 20회) | 관측 도메인 피크 (500 ms 평균) | GF/s/W |")
        lines.append("| --- | --- | --- | --- | --- |")
        for label, path, conds, pk in [
            ("CPU NEON FP32 FMA (12T, 고정 작업량)", rcpu, {"kernel": "neon_fp32_fma_peak", "threads": "12"}, c_pk_w),
            ("Metal GPU MPS FP32 (`N=2048`)", rgpu, {"kernel": "mps_sgemm", "problem_size": "2048"}, g_pk_w),
            ("Metal GPU MPS FP16 (`N=2048`)", rgpu, {"kernel": "mps_hgemm", "problem_size": "2048"}, g_pk_w),
        ]:
            gf = load_csv_val(path, "gflops_median", **conds)
            ms = load_csv_val(path, "time_median_ms", **conds)
            if gf is None or ms is None or not pk:
                continue
            total_ms = ms * FULL_MODE_RUNS
            ratio = f"`>= {gf / pk:.1f}`" if total_ms >= 1000.0 else "`N/A`"
            lines.append(f"| {label} | `{gf:.1f} GF/s` | `{total_ms:.0f} ms` | `{pk:.2f} W` | {ratio} |")
        lines.append("")

    out_md.write_text("\n".join(lines) + "\n", encoding="utf-8")


def self_test() -> int:
    sample = {
        "hw_model": "TestModel",
        "processor": {
            "cpu_power": 4200.0,
            "gpu_power": 1800.0,
            "combined_power": 6000.0,
            "clusters": [
                {"name": "S-Cluster", "freq_hz": 4.2e9, "idle_ratio": 0.2},
                {"name": "P-Cluster", "freq_hz": 3.4e9, "idle_ratio": 0.5},
                {"name": "E-Cluster", "freq_hz": 2.1e9, "idle_ratio": 0.8},
            ],
        },
        "gpu": {"freq_hz": 1500.0, "idle_ratio": 0.5},
    }
    blob = plistlib.dumps(sample) + b"\x00" + plistlib.dumps(sample)
    docs = parse_plist_stream(blob)
    summary = summarize_samples(docs)
    assert summary["samples"] == 2
    assert abs(summary["cpu_power_mw"] - 4200.0) < 1e-6
    assert abs(summary["clusters"]["S-Cluster"]["avg_freq_mhz"] - 4200.0) < 1e-3
    assert abs(summary["clusters"]["E-Cluster"]["avg_active_pct"] - 20.0) < 1e-3
    assert abs(summary["gpu"]["avg_active_freq_mhz"] - 1500.0) < 1e-3
    print("[parse_powermetrics] self-test PASS:", json.dumps(summary))
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Powermetrics plist parser & validator")
    parser.add_argument("--input", default=None, help="Path to powermetrics plist output file")
    parser.add_argument("--results-dir", default=None, help="Optional benchmark results dir")
    parser.add_argument("--tag", default=None, help="Optional benchmark run tag paired with plist")
    parser.add_argument("--plot-out", default=None, help="Optional PNG timeline plot output path")
    parser.add_argument("--md-out", default=None, help="Optional Markdown validation report path")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()

    if args.self_test:
        return self_test()
    if not args.input:
        print(json.dumps(summarize_samples([]), indent=2))
        return 0
    path = Path(args.input)
    if not path.exists():
        print(json.dumps(summarize_samples([]), indent=2))
        return 0
    docs = parse_plist_stream(path.read_bytes())
    summary = summarize_samples(docs)
    if args.plot_out and docs:
        write_timeline_plot(docs, Path(args.plot_out))
    if args.md_out:
        res_dir = Path(args.results_dir) if args.results_dir else None
        plot_name = Path(args.plot_out).name if args.plot_out else None
        write_validation_md(summary, res_dir, args.tag, plot_name, Path(args.md_out))
    print(json.dumps(summary, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
