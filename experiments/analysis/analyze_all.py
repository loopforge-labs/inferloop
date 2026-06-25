#!/usr/bin/env python3
"""Comprehensive analysis of all experiment data."""
import csv, os, sys

def percentile(data, p):
    if not data: return 0
    s = sorted(data)
    k = (len(s) - 1) * p / 100
    f = int(k)
    c = min(f + 1, len(s) - 1)
    return s[f] + (k - f) * (s[c] - s[f])

def analyze(path, system):
    if not os.path.exists(path):
        return None
    with open(path) as f:
        rows = list(csv.DictReader(f))
    if not rows: return None

    ok = fail = reject = total_out = 0
    e2e_ok = []
    ttft_ok = []
    submit_list = []
    finish_list = []

    for r in rows:
        if system == "il":
            sc = r.get("status_class", "")
            is_ok = sc == "ok"
            is_reject = sc in ("queue_full", "send_fail")
        else:
            sc = r.get("status", "")
            is_ok = sc == "200"
            is_reject = False

        if is_ok:
            ok += 1
            out = int(r.get("output_tokens", 0))
            total_out += out
            e2e = int(r.get("e2e_us", 0))
            ttft = int(r.get("ttft_us", 0))
            e2e_ok.append(e2e)
            ttft_ok.append(ttft)
            sub = int(r.get("submit_us", 0))
            submit_list.append(sub)
            finish_list.append(sub + e2e)
        elif is_reject:
            reject += 1
        else:
            fail += 1

    wall_s = (max(finish_list) - min(submit_list)) / 1e6 if finish_list else 1
    return {
        "total": len(rows),
        "ok": ok, "reject": reject, "fail": fail,
        "total_out": total_out,
        "tok_s": total_out / wall_s if wall_s > 0 else 0,
        "wall_s": wall_s,
        "e2e_p50": percentile(e2e_ok, 50) / 1e6,
        "e2e_p99": percentile(e2e_ok, 99) / 1e6,
        "ttft_p50": percentile(ttft_ok, 50) / 1e6,
        "ttft_p99": percentile(ttft_ok, 99) / 1e6,
    }

BASE = "out/experiments/exp_20260331"

print("=" * 130)
print("PART 1: Rate Sweep (50 req x 2048 tok)")
print("=" * 130)
hdr = f"{'Rate':>5} {'System':>8} | {'N':>3} {'OK':>3} {'Rej':>3} {'Fail':>3} | {'tok/s':>7} {'Wall(s)':>8} | {'E2E P50':>8} {'E2E P99':>8} | {'TTFT P50':>9} {'TTFT P99':>9}"
print(hdr)
print("-" * 130)
for rate in [5, 10, 20, 25, 30, 35, 38, 50]:
    for name, pfx in [("vLLM","vllm"), ("TRT","trtllm"), ("IL","il")]:
        p = os.path.join(BASE, "rate_sweep", f"{pfx}_r{rate}.csv")
        r = analyze(p, pfx)
        if r:
            print(f"{rate:>5} {name:>8} | {r['total']:>3} {r['ok']:>3} {r['reject']:>3} {r['fail']:>3} | {r['tok_s']:>7.0f} {r['wall_s']:>8.1f} | {r['e2e_p50']:>8.1f} {r['e2e_p99']:>8.1f} | {r['ttft_p50']:>9.1f} {r['ttft_p99']:>9.1f}")
    print()

print("\n" + "=" * 130)
print("PART 2: Cliff Push (200 req x 2048 tok, rate=50)")
print("=" * 130)
print(hdr.replace("Rate", "Test"))
print("-" * 130)
tests = [
    ("vLLM-200", "cliff_push/cliff_vllm_n200_r50.csv", "vllm"),
    ("TRT-200",  "cliff_push/cliff_trtllm_n200_r50.csv", "trtllm"),
    ("IL-200a",  "cliff_push/results_il_n200_r50.csv", "il"),
    ("IL-200b",  "cliff_push/il_s32_c128_n200.csv", "il"),
    ("vLLM-100", "cliff_push/cliff_vllm_n100_r50.csv", "vllm"),
    ("TRT-100",  "cliff_push/cliff_trtllm_n100_r50.csv", "trtllm"),
]
for label, path, sys in tests:
    p = os.path.join(BASE, path)
    r = analyze(p, sys)
    if r:
        print(f"{label:>8} | {r['total']:>3} {r['ok']:>3} {r['reject']:>3} {r['fail']:>3} | {r['tok_s']:>7.0f} {r['wall_s']:>8.1f} | {r['e2e_p50']:>8.1f} {r['e2e_p99']:>8.1f} | {r['ttft_p50']:>9.1f} {r['ttft_p99']:>9.1f}")

print("\n" + "=" * 130)
print("PART 3: Sanity Check Summary")
print("=" * 130)
print("InferLoop n=20: tok/s=613, E2E P99=66.8s  (within max_seq=32)")
print("TRT-LLM  n=20: tok/s=592, E2E P99=69.2s  (within max_seq=32)")
print("=> InferLoop +3.6% throughput when within capacity")
print()
print("InferLoop n=50: tok/s=477, E2E P99=214.6s (exceeds max_seq=32, queuing)")
print("TRT-LLM  n=50: tok/s=720, E2E P99=142.2s (batches efficiently)")
print("=> TRT-LLM +51% when InferLoop is over capacity")
