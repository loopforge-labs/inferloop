#!/usr/bin/env python3
"""
Post-processing analysis for InferLoop paper experiments.
Generates:
  1. SLO attainment curves (% requests meeting TTFT SLO at each rate)
  2. Normalized latency (s/token)
  3. Merged comparison tables (InferLoop vs vLLM)
  4. CSV outputs for pgfplots
"""

from __future__ import annotations

import argparse
import csv
import os
import sys
from pathlib import Path
from typing import Dict, List, Tuple


def load_raw_csv(path: Path) -> List[Dict[str, str]]:
    with open(path, "r", newline="") as f:
        return list(csv.DictReader(f))


def load_summary_csv(path: Path) -> List[Dict[str, str]]:
    with open(path, "r", newline="") as f:
        return list(csv.DictReader(f))


def compute_slo_attainment(
    raw_dir: Path,
    rates: List[int],
    slo_thresholds_ms: List[int],
    prefix: str = "results_rate_",
    ttft_field: str = "ttft_us",
    status_field: str = "status",
) -> Dict[int, Dict[int, float]]:
    """
    For each rate and SLO threshold, compute fraction of requests meeting TTFT < threshold.
    Returns: {rate: {slo_ms: attainment_fraction}}
    """
    result = {}
    for rate in rates:
        csv_path = raw_dir / f"{prefix}{rate}.csv"
        if not csv_path.exists():
            continue
        rows = load_raw_csv(csv_path)
        total = len(rows)
        if total == 0:
            continue

        attainments = {}
        for slo_ms in slo_thresholds_ms:
            slo_us = slo_ms * 1000
            meeting = sum(
                1 for r in rows
                if int(r.get(status_field, "-1")) == 0
                and 0 < int(r.get(ttft_field, "0")) <= slo_us
            )
            attainments[slo_ms] = meeting / total
        result[rate] = attainments

    return result


def compute_slo_attainment_vllm(
    raw_dir: Path,
    rates: List[int],
    slo_thresholds_ms: List[int],
) -> Dict[int, Dict[int, float]]:
    """SLO attainment for vLLM raw CSV files."""
    return compute_slo_attainment(
        raw_dir, rates, slo_thresholds_ms,
        prefix="vllm_raw_rate_",
        ttft_field="ttft_us",
        status_field="status",
    )


def write_slo_pgfplots(
    attainments: Dict[str, Dict[int, Dict[int, float]]],
    slo_ms: int,
    out_path: Path,
):
    """Write SLO attainment data for a specific SLO threshold in pgfplots-friendly format."""
    all_rates = sorted(set(
        rate for system in attainments.values() for rate in system.keys()
    ))
    with open(out_path, "w", newline="") as f:
        writer = csv.writer(f)
        systems = sorted(attainments.keys())
        writer.writerow(["rate"] + systems)
        for rate in all_rates:
            row = [rate]
            for sys_name in systems:
                val = attainments.get(sys_name, {}).get(rate, {}).get(slo_ms, 0)
                row.append(f"{val:.4f}")
            writer.writerow(row)
    print(f"  SLO attainment (SLO={slo_ms}ms) -> {out_path}")


def write_comparison_table(
    inferloop_summary: Path,
    vllm_summary: Path,
    out_path: Path,
):
    """Merge InferLoop and vLLM summary CSVs into a side-by-side comparison."""
    il_rows = {int(r["rate_rps"]): r for r in load_summary_csv(inferloop_summary)}
    vl_rows = {int(r["rate_rps"]): r for r in load_summary_csv(vllm_summary)}
    all_rates = sorted(set(il_rows.keys()) | set(vl_rows.keys()))

    with open(out_path, "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow([
            "rate",
            "il_ok", "il_preempt", "il_ttft_p50", "il_ttft_p99", "il_e2e_p50", "il_e2e_p99",
            "vl_ok", "vl_failed", "vl_ttft_p50", "vl_ttft_p99", "vl_e2e_p50", "vl_e2e_p99",
        ])
        for rate in all_rates:
            il = il_rows.get(rate, {})
            vl = vl_rows.get(rate, {})
            writer.writerow([
                rate,
                il.get("ok", ""), il.get("preempted", ""),
                il.get("ttft_p50_us", ""), il.get("ttft_p99_us", ""),
                il.get("e2e_p50_us", ""), il.get("e2e_p99_us", ""),
                vl.get("ok", ""), vl.get("failed", ""),
                vl.get("ttft_p50_us", ""), vl.get("ttft_p99_us", ""),
                vl.get("e2e_p50_us", ""), vl.get("e2e_p99_us", ""),
            ])
    print(f"  Comparison table -> {out_path}")


def main():
    parser = argparse.ArgumentParser(description="Analyze InferLoop experiment results")
    parser.add_argument("--result-dir", required=True, help="Root result directory")
    parser.add_argument("--rates", default="1,2,5,10,20", help="Rates to analyze")
    parser.add_argument("--slo-thresholds", default="500,1000,2000,5000,10000",
                        help="TTFT SLO thresholds in ms")
    args = parser.parse_args()

    result_dir = Path(args.result_dir)
    rates = [int(r) for r in args.rates.split(",")]
    slo_thresholds = [int(s) for s in args.slo_thresholds.split(",")]
    out_dir = result_dir / "analysis"
    out_dir.mkdir(parents=True, exist_ok=True)

    print(f"Analyzing: {result_dir}")
    print(f"Rates: {rates}, SLO thresholds: {slo_thresholds}ms")

    all_attainments = {}

    il_full_dir = result_dir / "inferloop_full"
    if il_full_dir.exists():
        att = compute_slo_attainment(il_full_dir, rates, slo_thresholds)
        if att:
            all_attainments["InferLoop"] = att

    il_nobp_dir = result_dir / "inferloop_no_bp"
    if il_nobp_dir.exists():
        att = compute_slo_attainment(il_nobp_dir, rates, slo_thresholds)
        if att:
            all_attainments["InferLoop-R2"] = att

    vllm_dir = result_dir / "vllm_baseline"
    if vllm_dir.exists():
        att = compute_slo_attainment_vllm(vllm_dir, rates, slo_thresholds)
        if att:
            all_attainments["vLLM"] = att

    if all_attainments:
        for slo in slo_thresholds:
            write_slo_pgfplots(all_attainments, slo, out_dir / f"slo_attainment_{slo}ms.csv")

    il_summary = il_full_dir / "inferloop_sweep_summary.csv"
    vl_summary = vllm_dir / "vllm_sweep_summary.csv" if vllm_dir.exists() else None
    if il_summary.exists() and vl_summary and vl_summary.exists():
        write_comparison_table(il_summary, vl_summary, out_dir / "comparison.csv")

    print(f"\nAnalysis complete. Output: {out_dir}")


if __name__ == "__main__":
    main()
