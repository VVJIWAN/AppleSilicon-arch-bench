#!/usr/bin/env python3
"""Optional parser for `sudo powermetrics --samplers cpu_power,gpu_power -f plist`.

Leaves missing or uncollected metrics as JSON `null` (never `0`).
"""

from __future__ import annotations

import argparse
import json
import plistlib
from pathlib import Path
from typing import Any


def parse_plist_stream(raw: bytes) -> list[dict[str, Any]]:
    """Split NUL-delimited powermetrics plist chunks and parse each."""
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


def summarize_samples(docs: list[dict[str, Any]]) -> dict[str, Any]:
    if not docs:
        return {
            "samples": 0,
            "cpu_power_mw": None,
            "gpu_power_mw": None,
            "clusters": {},
            "note": "No valid powermetrics plist samples found.",
        }

    cpu_powers: list[float] = []
    gpu_powers: list[float] = []
    cluster_stats: dict[str, dict[str, list[float]]] = {}

    for d in docs:
        proc = d.get("processor")
        if not isinstance(proc, dict):
            continue
        if isinstance(proc.get("cpu_power"), (int, float)):
            cpu_powers.append(float(proc["cpu_power"]))
        if isinstance(proc.get("gpu_power"), (int, float)):
            gpu_powers.append(float(proc["gpu_power"]))
        clusters = proc.get("clusters")
        if isinstance(clusters, list):
            for cl in clusters:
                if not isinstance(cl, dict):
                    continue
                name = str(cl.get("name", "unknown"))
                entry = cluster_stats.setdefault(name, {"freq_hz": [], "idle_ratio": []})
                if isinstance(cl.get("freq_hz"), (int, float)):
                    entry["freq_hz"].append(float(cl["freq_hz"]))
                if isinstance(cl.get("idle_ratio"), (int, float)):
                    entry["idle_ratio"].append(float(cl["idle_ratio"]))

    def avg_or_none(vals: list[float]) -> float | None:
        return (sum(vals) / len(vals)) if vals else None

    out_clusters: dict[str, dict[str, float | None]] = {}
    for name, entry in sorted(cluster_stats.items()):
        f_hz = avg_or_none(entry["freq_hz"])
        idle = avg_or_none(entry["idle_ratio"])
        out_clusters[name] = {
            "avg_freq_mhz": (f_hz / 1e6) if f_hz is not None else None,
            "avg_active_pct": ((1.0 - idle) * 100.0) if idle is not None else None,
        }

    return {
        "samples": len(docs),
        "cpu_power_mw": avg_or_none(cpu_powers),
        "gpu_power_mw": avg_or_none(gpu_powers),
        "clusters": out_clusters,
    }


def self_test() -> int:
    sample = {
        "processor": {
            "cpu_power": 4200.0,
            "gpu_power": 1800.0,
            "clusters": [
                {"name": "S-Cluster", "freq_hz": 4.2e9, "idle_ratio": 0.2},
                {"name": "P-Cluster", "freq_hz": 3.4e9, "idle_ratio": 0.5},
                {"name": "E-Cluster", "freq_hz": 2.1e9, "idle_ratio": 0.8},
            ],
        }
    }
    blob = plistlib.dumps(sample) + b"\x00" + plistlib.dumps(sample)
    docs = parse_plist_stream(blob)
    summary = summarize_samples(docs)
    assert summary["samples"] == 2
    assert abs(summary["cpu_power_mw"] - 4200.0) < 1e-6
    assert abs(summary["clusters"]["S-Cluster"]["avg_freq_mhz"] - 4200.0) < 1e-3
    assert abs(summary["clusters"]["E-Cluster"]["avg_active_pct"] - 20.0) < 1e-3
    print("[parse_powermetrics] self-test PASS:", json.dumps(summary))
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Optional powermetrics plist parser")
    parser.add_argument("--input", default=None, help="Path to powermetrics plist output file")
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
    summary = summarize_samples(parse_plist_stream(path.read_bytes()))
    print(json.dumps(summary, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
