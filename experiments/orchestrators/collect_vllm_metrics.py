#!/usr/bin/env python3
"""
Poll vLLM /metrics endpoint and log KV cache utilization, running/waiting
counts, and preemption counters.  Runs until killed (Ctrl+C or SIGTERM).
"""

import argparse
import csv
import re
import signal
import sys
import time
import urllib.request

METRICS_OF_INTEREST = [
    "vllm:num_requests_running",
    "vllm:num_requests_waiting",
    "vllm:kv_cache_usage_perc",
    "vllm:num_preemptions_total",
    "vllm:num_generation_tokens_total",
    "vllm:num_prompt_tokens_total",
]

stop = False
def _handle_sig(sig, frame):
    global stop
    stop = True

signal.signal(signal.SIGTERM, _handle_sig)
signal.signal(signal.SIGINT, _handle_sig)


def scrape(url: str) -> dict:
    try:
        with urllib.request.urlopen(url, timeout=5) as resp:
            text = resp.read().decode()
    except Exception:
        return {}
    out = {}
    for line in text.splitlines():
        if line.startswith("#"):
            continue
        for metric in METRICS_OF_INTEREST:
            if line.startswith(metric):
                parts = line.split()
                if len(parts) >= 2:
                    try:
                        out[metric] = float(parts[-1])
                    except ValueError:
                        pass
    return out


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--url", default="http://localhost:8000")
    parser.add_argument("--interval", type=float, default=1.0)
    parser.add_argument("--out", required=True, help="Output CSV path")
    args = parser.parse_args()

    metrics_url = f"{args.url}/metrics"
    fieldnames = ["epoch_s", "elapsed_s"] + METRICS_OF_INTEREST
    t0 = time.time()

    with open(args.out, "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        writer.writeheader()

        while not stop:
            now = time.time()
            row = {"epoch_s": f"{now:.3f}", "elapsed_s": f"{now - t0:.3f}"}
            data = scrape(metrics_url)
            for m in METRICS_OF_INTEREST:
                row[m] = data.get(m, "")
            writer.writerow(row)
            f.flush()
            time.sleep(args.interval)

    print(f"Collected {args.out}", file=sys.stderr)


if __name__ == "__main__":
    main()
