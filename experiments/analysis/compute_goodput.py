#!/usr/bin/env python3
"""
E-R5: Goodput (SLO-Based) Post-Processing

Scans a paper experiment result directory, computes goodput at various
TTFT SLO thresholds for every experiment variant, and writes:
  - Per-experiment goodput summary CSVs
  - A merged cross-experiment goodput comparison table
  - pgfplots-friendly CSVs for the paper figure

Goodput = fraction of total submitted requests that:
  (a) completed successfully AND
  (b) achieved TTFT ≤ SLO threshold

No new experiments needed — works entirely from existing raw CSVs.
"""

from __future__ import annotations

import argparse
import csv
import os
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple


TTFT_SLO_DEFAULTS = [1000, 2000, 5000, 10000, 30000, 60000]  # ms


def find_raw_csvs(directory: Path) -> List[Tuple[int, Path]]:
    """Find raw per-rate CSVs.  Returns [(rate, path), ...] sorted by rate."""
    found = []
    for p in directory.rglob("*.csv"):
        name = p.stem
        for prefix in ("results_rate_", "vllm_raw_rate_"):
            if name.startswith(prefix):
                try:
                    rate = int(name[len(prefix):])
                    found.append((rate, p))
                except ValueError:
                    pass
    found.sort(key=lambda x: x[0])
    return found


def detect_csv_type(path: Path) -> str:
    """Detect whether a CSV is InferLoop or vLLM format."""
    with open(path, "r") as f:
        header = f.readline().strip()
    if "status_code" in header:
        return "inferloop"
    return "vllm"


def load_rows(path: Path) -> List[Dict[str, str]]:
    with open(path, "r", newline="") as f:
        return list(csv.DictReader(f))


def compute_goodput_for_file(
    path: Path,
    slo_thresholds_ms: List[int],
) -> Dict[str, object]:
    """Compute goodput metrics for a single rate CSV.

    Returns dict with keys: total, ok, and goodput_<slo_ms> for each threshold.
    """
    rows = load_rows(path)
    total = len(rows)
    if total == 0:
        result: Dict[str, object] = {"total": 0, "ok": 0}
        for slo in slo_thresholds_ms:
            result[f"goodput_{slo}ms"] = 0.0
        return result

    csv_type = detect_csv_type(path)
    status_ok_key = "status_code" if csv_type == "inferloop" else "status"
    ok_val = "0"

    ok_rows = []
    for r in rows:
        if r.get(status_ok_key, "-1") == ok_val:
            ttft = int(r.get("ttft_us", "0"))
            if ttft > 0:
                ok_rows.append(ttft)

    result = {"total": total, "ok": len(ok_rows)}
    for slo_ms in slo_thresholds_ms:
        slo_us = slo_ms * 1000
        meeting = sum(1 for t in ok_rows if t <= slo_us)
        result[f"goodput_{slo_ms}ms"] = meeting / total
    return result


def scan_experiment_dir(
    exp_dir: Path,
    slo_thresholds_ms: List[int],
) -> Optional[Dict[int, Dict[str, object]]]:
    """Scan an experiment directory for raw CSVs and compute goodput per rate."""
    csvs = find_raw_csvs(exp_dir)
    if not csvs:
        return None

    results = {}
    for rate, path in csvs:
        results[rate] = compute_goodput_for_file(path, slo_thresholds_ms)
        results[rate]["rate"] = rate
    return results


def write_goodput_csv(
    data: Dict[int, Dict[str, object]],
    slo_thresholds_ms: List[int],
    out_path: Path,
):
    """Write per-experiment goodput summary."""
    out_path.parent.mkdir(parents=True, exist_ok=True)
    rates = sorted(data.keys())
    slo_cols = [f"goodput_{s}ms" for s in slo_thresholds_ms]

    with open(out_path, "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["rate", "total", "ok"] + slo_cols)
        for rate in rates:
            d = data[rate]
            row = [rate, d["total"], d["ok"]]
            for col in slo_cols:
                row.append(f"{d[col]:.4f}")
            writer.writerow(row)
    print(f"  goodput summary -> {out_path}")


def write_merged_pgfplots(
    all_results: Dict[str, Dict[int, Dict[str, object]]],
    slo_ms: int,
    out_path: Path,
):
    """Write cross-experiment goodput at a specific SLO for pgfplots."""
    out_path.parent.mkdir(parents=True, exist_ok=True)
    systems = sorted(all_results.keys())
    all_rates = sorted(set(
        rate for sys_data in all_results.values() for rate in sys_data.keys()
    ))

    col_name = f"goodput_{slo_ms}ms"
    with open(out_path, "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["rate"] + systems)
        for rate in all_rates:
            row = [rate]
            for sys_name in systems:
                val = all_results.get(sys_name, {}).get(rate, {}).get(col_name, "")
                row.append(f"{val:.4f}" if isinstance(val, float) else "")
            writer.writerow(row)
    print(f"  pgfplots goodput (SLO={slo_ms}ms) -> {out_path}")


EXPERIMENT_LABELS = {
    "e1_vllm_kv":       "vLLM-bare-KV",
    "e2_vllm_mod":      "vLLM-bare-mod",
    "e1_inferloop_kv":  "InferLoop-KV",
    "e2_inferloop_mod": "InferLoop-mod",
    "e_r2_natural_kv":  None,  # has subdirs vllm/inferloop
    "e_tp_single":      None,
    "e_tp_dual":        None,
    "e_r1_distributed": None,
}


def discover_experiments(result_root: Path) -> Dict[str, Path]:
    """Discover experiment subdirectories under the result root.

    Returns {label: path} for each experiment variant found.
    """
    experiments = {}
    for child in sorted(result_root.iterdir()):
        if not child.is_dir():
            continue
        name = child.name

        if name.startswith("e_r0_"):
            for n_dir in sorted(child.iterdir()):
                if n_dir.is_dir():
                    label = f"vLLM-cap-{n_dir.name}-{name.split('_')[-1]}"
                    experiments[label] = n_dir

        elif name in ("e_r2_natural_kv", "e_tp_single", "e_tp_dual", "e_r1_distributed"):
            for sub in sorted(child.iterdir()):
                if sub.is_dir():
                    label = f"{name}/{sub.name}"
                    experiments[label] = sub

        elif name.startswith("e4_ablation_"):
            workload = name.split("_")[-1]
            for cfg_dir in sorted(child.iterdir()):
                if cfg_dir.is_dir():
                    label = f"ablation-{cfg_dir.name}-{workload}"
                    experiments[label] = cfg_dir

        elif name.startswith("e5_output_sweep"):
            for ot_dir in sorted(child.iterdir()):
                if ot_dir.is_dir():
                    label = f"output-sweep-{ot_dir.name}"
                    experiments[label] = ot_dir

        elif name.startswith("e_r3_max_tokens"):
            for mt_dir in sorted(child.iterdir()):
                if mt_dir.is_dir():
                    label = f"max-tokens-{mt_dir.name}"
                    experiments[label] = mt_dir

        elif name.startswith("e_r6_gpu_util"):
            continue  # GPU util is a separate analysis

        else:
            csvs = find_raw_csvs(child)
            if csvs:
                label = EXPERIMENT_LABELS.get(name, name)
                if label is not None:
                    experiments[label] = child

    return experiments


def main():
    parser = argparse.ArgumentParser(
        description="E-R5: Compute goodput (SLO-based) from experiment CSVs"
    )
    parser.add_argument(
        "--result-dir", required=True,
        help="Root result directory (e.g. result/paper_20260312_*)"
    )
    parser.add_argument(
        "--slo-thresholds", default=",".join(str(s) for s in TTFT_SLO_DEFAULTS),
        help="Comma-separated TTFT SLO thresholds in ms (default: 1000,...,60000)"
    )
    args = parser.parse_args()

    result_dir = Path(args.result_dir)
    if not result_dir.exists():
        print(f"ERROR: {result_dir} does not exist", file=sys.stderr)
        sys.exit(1)

    slo_thresholds = [int(s) for s in args.slo_thresholds.split(",")]
    out_dir = result_dir / "e_r5_goodput"
    out_dir.mkdir(parents=True, exist_ok=True)

    experiments = discover_experiments(result_dir)
    if not experiments:
        print(f"No experiments found under {result_dir}", file=sys.stderr)
        sys.exit(1)

    print(f"Result dir: {result_dir}")
    print(f"SLO thresholds: {slo_thresholds} ms")
    print(f"Discovered {len(experiments)} experiment variants:\n")

    all_results: Dict[str, Dict[int, Dict[str, object]]] = {}

    for label, exp_path in sorted(experiments.items()):
        print(f"[{label}] {exp_path}")
        data = scan_experiment_dir(exp_path, slo_thresholds)
        if data is None:
            print("  (no raw CSVs found, skipping)")
            continue
        all_results[label] = data

        safe_label = label.replace("/", "_").replace(" ", "_")
        write_goodput_csv(data, slo_thresholds, out_dir / f"goodput_{safe_label}.csv")

    if not all_results:
        print("\nNo data found to analyze.")
        sys.exit(1)

    # Key comparisons for the paper: head-to-head experiments
    key_experiments = {}
    for label in all_results:
        if any(k in label for k in ("InferLoop-KV", "InferLoop-mod",
                                     "vLLM-bare-KV", "vLLM-bare-mod",
                                     "vLLM-cap-")):
            key_experiments[label] = all_results[label]

    if key_experiments:
        for slo in slo_thresholds:
            write_merged_pgfplots(
                key_experiments, slo,
                out_dir / f"goodput_comparison_slo{slo}ms.csv"
            )

    # Summary table: for each experiment, show goodput at all SLO levels for one rate
    summary_path = out_dir / "goodput_summary.csv"
    with open(summary_path, "w", newline="") as f:
        writer = csv.writer(f)
        slo_cols = [f"goodput_{s}ms" for s in slo_thresholds]
        writer.writerow(["experiment", "rate", "total", "ok", "ok_pct"] + slo_cols)
        for label in sorted(all_results.keys()):
            for rate in sorted(all_results[label].keys()):
                d = all_results[label][rate]
                total = d["total"]
                ok = d["ok"]
                ok_pct = f"{ok/total*100:.1f}" if total > 0 else "0.0"
                row = [label, rate, total, ok, ok_pct]
                for col in slo_cols:
                    val = d.get(col, 0.0)
                    row.append(f"{val*100:.1f}" if isinstance(val, float) else "")
                writer.writerow(row)
    print(f"\n  Master summary -> {summary_path}")

    print(f"\n=== E-R5 Goodput analysis complete ===")
    print(f"Output: {out_dir}")


if __name__ == "__main__":
    main()
