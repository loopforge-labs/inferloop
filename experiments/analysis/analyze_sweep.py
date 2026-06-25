#!/usr/bin/env python3
"""Analyze rate sweep CSVs for InferLoop / TRT-LLM / vLLM."""
import csv, os, sys, statistics

SWEEP_DIR = "out/experiments/exp_20260331/rate_sweep"
RATES = [5, 10, 20, 25, 30, 35, 38, 50]

def percentile(data, p):
    if not data:
        return 0
    s = sorted(data)
    k = (len(s) - 1) * p / 100
    f = int(k)
    c = f + 1 if f + 1 < len(s) else f
    return s[f] + (k - f) * (s[c] - s[f])

def analyze_csv(path, system):
    if not os.path.exists(path):
        return None
    with open(path) as f:
        reader = csv.DictReader(f)
        rows = list(reader)
    if not rows:
        return None

    ok = 0
    fail = 0
    e2e_list = []
    ttft_list = []
    total_out = 0
    submit_times = []
    finish_times = []

    for r in rows:
        if system == "il":
            status = r.get("status_class", "")
            is_ok = status == "ok"
        else:
            status = r.get("status", "")
            is_ok = status == "200"

        if is_ok:
            ok += 1
            out = int(r.get("output_tokens", 0))
            total_out += out
            e2e = int(r.get("e2e_us", 0))
            ttft = int(r.get("ttft_us", 0))
            e2e_list.append(e2e)
            ttft_list.append(ttft)
            sub = int(r.get("submit_us", 0))
            submit_times.append(sub)
            finish_times.append(sub + e2e)
        else:
            fail += 1

    if not finish_times:
        return {"ok": ok, "fail": fail, "total_out": 0, "tok_s": 0,
                "e2e_p50": 0, "e2e_p99": 0, "ttft_p50": 0, "ttft_p99": 0}

    wall_us = max(finish_times) - min(submit_times)
    wall_s = wall_us / 1e6 if wall_us > 0 else 1
    tok_s = total_out / wall_s

    return {
        "ok": ok,
        "fail": fail,
        "total_out": total_out,
        "tok_s": tok_s,
        "e2e_p50": percentile(e2e_list, 50) / 1e6,
        "e2e_p99": percentile(e2e_list, 99) / 1e6,
        "ttft_p50": percentile(ttft_list, 50) / 1e6,
        "ttft_p99": percentile(ttft_list, 99) / 1e6,
    }

print(f"{'Rate':>5} | {'System':>8} | {'OK':>4} {'Fail':>4} | {'tok/s':>8} | {'E2E P50(s)':>10} {'E2E P99(s)':>10} | {'TTFT P50(s)':>11} {'TTFT P99(s)':>11}")
print("-" * 110)

for rate in RATES:
    for sys_name, prefix in [("vLLM", "vllm"), ("TRT-LLM", "trtllm"), ("IL", "il")]:
        path = os.path.join(SWEEP_DIR, f"{prefix}_r{rate}.csv")
        res = analyze_csv(path, prefix)
        if res:
            print(f"{rate:>5} | {sys_name:>8} | {res['ok']:>4} {res['fail']:>4} | {res['tok_s']:>8.1f} | {res['e2e_p50']:>10.2f} {res['e2e_p99']:>10.2f} | {res['ttft_p50']:>11.2f} {res['ttft_p99']:>11.2f}")
        else:
            print(f"{rate:>5} | {sys_name:>8} | NO DATA")
    print()
