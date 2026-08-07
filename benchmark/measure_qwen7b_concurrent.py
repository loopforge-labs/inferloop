#!/usr/bin/env python3
"""Measure concurrent streamed Qwen2.5-7B requests."""

import argparse
import json
import statistics
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from measure_qwen7b_stream import measure_inferloop, measure_ollama


def public_result(run: dict) -> dict:
    return {key: value for key, value in run.items() if not key.startswith("_")}


def run_batch(measure, url, model, prompt, max_tokens, concurrency):
    barrier = threading.Barrier(concurrency)

    def run_one():
        barrier.wait()
        return measure(url, model, prompt, max_tokens)

    with ThreadPoolExecutor(max_workers=concurrency) as executor:
        runs = list(executor.map(lambda _: run_one(), range(concurrency)))
    first_content = min(run["_first_content_ns"] for run in runs)
    last_content = max(run["_last_content_ns"] for run in runs)
    decode_tokens = sum(max(run["completion_tokens"] - 1, 0) for run in runs)
    decode_seconds = max((last_content - first_content) / 1e9, 1e-9)
    return {
        "aggregate_decode_tokens_per_sec": decode_tokens / decode_seconds,
        "requests": [public_result(run) for run in runs],
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--engine", choices=("inferloop", "ollama"), required=True)
    parser.add_argument("--url", required=True)
    parser.add_argument("--model", required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--concurrency", type=int, default=8)
    parser.add_argument("--batches", type=int, default=3)
    parser.add_argument("--warmup", type=int, default=1)
    parser.add_argument("--max-tokens", type=int, default=32)
    parser.add_argument(
        "--prompt",
        default="Explain in one sentence why deterministic memory limits matter for edge AI.",
    )
    args = parser.parse_args()
    if args.concurrency <= 0 or args.batches <= 0 or args.warmup < 0:
        parser.error("concurrency and batches must be positive; warmup cannot be negative")

    measure = measure_inferloop if args.engine == "inferloop" else measure_ollama
    for _ in range(args.warmup):
        run_batch(
            measure,
            args.url,
            args.model,
            args.prompt,
            args.max_tokens,
            args.concurrency,
        )
    batches = [
        run_batch(
            measure,
            args.url,
            args.model,
            args.prompt,
            args.max_tokens,
            args.concurrency,
        )
        for _ in range(args.batches)
    ]
    requests = [request for batch in batches for request in batch["requests"]]
    result = {
        "engine": args.engine,
        "model": args.model,
        "prompt": args.prompt,
        "max_tokens": args.max_tokens,
        "concurrency": args.concurrency,
        "warmup_batches": args.warmup,
        "measured_batches": args.batches,
        "measured_requests": len(requests),
        "ttft_ms_median": statistics.median(
            request["ttft_ms"] for request in requests
        ),
        "per_request_decode_tokens_per_sec_median": statistics.median(
            request["decode_tokens_per_sec"] for request in requests
        ),
        "aggregate_decode_tokens_per_sec_median": statistics.median(
            batch["aggregate_decode_tokens_per_sec"] for batch in batches
        ),
        "batches": batches,
    }
    args.output.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n")
    print(json.dumps(result, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
