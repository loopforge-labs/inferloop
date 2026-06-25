#!/usr/bin/env python3
"""Final comprehensive analysis of all InferLoop experiments."""
import csv, os

BASE = "out/experiments/exp_20260331"

def percentile(data, p):
    if not data: return 0
    s = sorted(data)
    k = (len(s) - 1) * p / 100
    f = int(k)
    c = min(f + 1, len(s) - 1)
    return s[f] + (k - f) * (s[c] - s[f])

def analyze(path, sys_type):
    if not os.path.exists(path):
        return None
    with open(path) as f:
        rows = list(csv.DictReader(f))
    if not rows: return None

    ok = fail = reject = total_out = 0
    e2e_ok = []; ttft_ok = []; sub = []; fin = []
    reject_types = {}

    for r in rows:
        if sys_type == "il":
            sc = r.get("status_class", "")
            is_ok = sc == "ok"
            is_reject = sc in ("queue_full", "send_fail", "no_downstream")
            if not is_ok and not is_reject:
                is_reject = True
            if not is_ok:
                reject_types[sc] = reject_types.get(sc, 0) + 1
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
            s = int(r.get("submit_us", 0))
            sub.append(s)
            fin.append(s + e2e)
        elif is_reject:
            reject += 1
        else:
            fail += 1

    wall_s = (max(fin) - min(sub)) / 1e6 if fin else 1
    return {
        "total": len(rows), "ok": ok, "reject": reject, "fail": fail,
        "total_out": total_out,
        "tok_s": total_out / wall_s if wall_s > 0 else 0,
        "wall_s": wall_s,
        "e2e_p50": percentile(e2e_ok, 50) / 1e6,
        "e2e_p99": percentile(e2e_ok, 99) / 1e6,
        "ttft_p50": percentile(ttft_ok, 50) / 1e6,
        "ttft_p99": percentile(ttft_ok, 99) / 1e6,
        "reject_types": reject_types,
    }

def fmt_row(label, r):
    rt = ", ".join(f"{k}:{v}" for k,v in r["reject_types"].items()) if r.get("reject_types") else ""
    return (f"{label:<28} | {r['total']:>4} {r['ok']:>4} {r['reject']:>4} | "
            f"{r['tok_s']:>7.0f} {r['wall_s']:>8.0f} | "
            f"{r['e2e_p50']:>8.1f} {r['e2e_p99']:>8.1f} | {rt}")

hdr = f"{'Label':<28} | {'N':>4} {'OK':>4} {'Rej':>4} | {'tok/s':>7} {'Wall(s)':>8} | {'E2EP50':>8} {'E2EP99':>8} | Reject detail"
sep = "-" * 120

# ============================================================
print("=" * 120)
print("TABLE 1: P99 Scaling — Baseline vs InferLoop")
print("=" * 120)
print(hdr); print(sep)

scaling_data = [
    ("vLLM n=50",       "rate_sweep/vllm_r50.csv", "vllm"),
    ("TRT-LLM n=50",    "rate_sweep/trtllm_r50.csv", "trt"),
    ("vLLM n=100",       "cliff_push/cliff_vllm_n100_r50.csv", "vllm"),
    ("TRT-LLM n=100",    "cliff_push/cliff_trtllm_n100_r50.csv", "trt"),
    ("vLLM n=200",       "cliff_push/cliff_vllm_n200_r50.csv", "vllm"),
    ("TRT-LLM n=200",    "cliff_push/cliff_trtllm_n200_r50.csv", "trt"),
    ("vLLM n=400",       "scaling/vllm_n400_2048.csv", "vllm"),
    ("TRT-LLM n=400",    "scaling/trt_n400_2048.csv", "trt"),
    ("IL-Full n=20 (in cap)",  "inferloop_formal/full_n20_2048.csv", "il"),
    ("IL-Full n=200 (overload)","inferloop_formal/full_n200_2048.csv", "il"),
]

for label, path, st in scaling_data:
    r = analyze(os.path.join(BASE, path), st)
    if r:
        print(fmt_row(label, r))
    else:
        print(f"{label:<28} | NO DATA")
    if label.startswith("TRT-LLM n=") and not label.endswith("400"):
        print()

print()
print("=" * 120)
print("TABLE 2: Ablation — InferLoop Mechanisms (n=200, 2048 tok)")
print("=" * 120)
print(hdr); print(sep)

ablation_data = [
    ("Full (Credit+CliffGuard)",   "inferloop_formal/full_n200_2048.csv", "il"),
    ("NoCliffGuard (Credit only)", "inferloop_formal/nocliff_n200_2048.csv", "il"),
    ("NoControl (Greedy)",         "inferloop_formal/nocontrol_n200_2048.csv", "il"),
    ("--- Baselines ---",          None, None),
    ("TRT-LLM n=200",             "cliff_push/cliff_trtllm_n200_r50.csv", "trt"),
    ("vLLM n=200",                "cliff_push/cliff_vllm_n200_r50.csv", "vllm"),
]
for label, path, st in ablation_data:
    if path is None:
        print(sep)
        continue
    r = analyze(os.path.join(BASE, path), st)
    if r:
        print(fmt_row(label, r))

print()
print("=" * 120)
print("TABLE 3: Throughput Parity (Within Capacity)")
print("=" * 120)
print(hdr); print(sep)
parity = [
    ("IL-Full n=20",  "inferloop_formal/full_n20_2048.csv", "il"),
    ("TRT-LLM n=50 (rate=5)",  "rate_sweep/trtllm_r5.csv", "trt"),
    ("vLLM n=50 (rate=5)",     "rate_sweep/vllm_r5.csv", "vllm"),
]
for label, path, st in parity:
    r = analyze(os.path.join(BASE, path), st)
    if r: print(fmt_row(label, r))

print()
print("=" * 120)
print("KEY FINDINGS")
print("=" * 120)
# Compute P99 scaling for baselines
trt_p99s = []
vllm_p99s = []
for n, path_trt, path_vllm in [
    (50, "rate_sweep/trtllm_r50.csv", "rate_sweep/vllm_r50.csv"),
    (100, "cliff_push/cliff_trtllm_n100_r50.csv", "cliff_push/cliff_vllm_n100_r50.csv"),
    (200, "cliff_push/cliff_trtllm_n200_r50.csv", "cliff_push/cliff_vllm_n200_r50.csv"),
    (400, "scaling/trt_n400_2048.csv", "scaling/vllm_n400_2048.csv"),
]:
    rt = analyze(os.path.join(BASE, path_trt), "trt")
    rv = analyze(os.path.join(BASE, path_vllm), "vllm")
    if rt: trt_p99s.append((n, rt["e2e_p99"]))
    if rv: vllm_p99s.append((n, rv["e2e_p99"]))

il_full = analyze(os.path.join(BASE, "inferloop_formal/full_n200_2048.csv"), "il")
il_nocliff = analyze(os.path.join(BASE, "inferloop_formal/nocliff_n200_2048.csv"), "il")
il_nocontrol = analyze(os.path.join(BASE, "inferloop_formal/nocontrol_n200_2048.csv"), "il")

print(f"\n1. Baseline P99 Scaling (unbounded):")
for label, data in [("TRT-LLM", trt_p99s), ("vLLM", vllm_p99s)]:
    pts = " → ".join(f"n={n}: {p:.0f}s" for n, p in data)
    print(f"   {label}: {pts}")

if il_full:
    print(f"\n2. InferLoop Full Config (n=200):")
    print(f"   OK: {il_full['ok']}/{il_full['total']}, Reject: {il_full['reject']}")
    print(f"   E2E P99 (accepted): {il_full['e2e_p99']:.0f}s")
    print(f"   Throughput: {il_full['tok_s']:.0f} tok/s")

if il_nocliff:
    print(f"\n3. Ablation - No Cliff Guard (n=200):")
    print(f"   OK: {il_nocliff['ok']}/{il_nocliff['total']}, Reject: {il_nocliff['reject']}")
    print(f"   E2E P99: {il_nocliff['e2e_p99']:.0f}s")

if il_nocontrol:
    print(f"\n4. Ablation - No Control (n=200):")
    print(f"   OK: {il_nocontrol['ok']}/{il_nocontrol['total']}, Reject: {il_nocontrol['reject']}")
    print(f"   E2E P99: {il_nocontrol['e2e_p99']:.0f}s")
