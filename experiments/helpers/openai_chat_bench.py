#!/usr/bin/env python3
"""Run InferLoop gateway traffic through the official OpenAI Python SDK."""

from __future__ import annotations

import argparse
import csv
import random
import statistics
import sys
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path
from typing import Any


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Benchmark an OpenAI-compatible chat gateway using the official OpenAI SDK."
    )
    parser.add_argument("--base-url", required=True, help="OpenAI-compatible base URL, e.g. http://127.0.0.1:8080/v1")
    parser.add_argument("--api-key", default="inferloop-local", help="API key passed to the SDK")
    parser.add_argument("--model", default="inferloop-default")
    parser.add_argument("--requests", type=int, default=8)
    parser.add_argument("--concurrency", type=int, default=1)
    parser.add_argument("--tick-ms", type=int, default=0)
    parser.add_argument("--prompt-tokens", type=int, default=256)
    parser.add_argument("--prompt-stddev", type=int, default=0)
    parser.add_argument("--max-tokens", type=int, default=32)
    parser.add_argument("--csv-output", required=True)
    parser.add_argument("--timeout-sec", type=float, default=30.0)
    return parser.parse_args()


def sample_prompt_tokens(args: argparse.Namespace, request_id: int) -> int:
    if args.prompt_stddev <= 0:
        return max(1, args.prompt_tokens)
    rng = random.Random(request_id)
    return max(1, int(round(rng.gauss(args.prompt_tokens, args.prompt_stddev))))


def make_prompt(token_count: int, request_id: int) -> str:
    words = [f"token{(request_id + i) % 997}" for i in range(max(1, token_count))]
    return " ".join(words)


def percentile(values: list[float], pct: float) -> float:
    if not values:
        return 0.0
    ordered = sorted(values)
    index = min(len(ordered) - 1, int(round((pct / 100.0) * (len(ordered) - 1))))
    return ordered[index]


def run_one(client: Any, args: argparse.Namespace, request_id: int) -> dict[str, Any]:
    start = time.perf_counter()
    ttft_us = 0.0
    output_tokens = 0
    status_code = 200
    error = ""

    try:
        stream = client.chat.completions.create(
            model=args.model,
            messages=[{"role": "user", "content": make_prompt(sample_prompt_tokens(args, request_id), request_id)}],
            max_tokens=args.max_tokens,
            temperature=0,
            stream=True,
            timeout=args.timeout_sec,
        )
        for chunk in stream:
            now = time.perf_counter()
            for choice in chunk.choices:
                delta = getattr(choice, "delta", None)
                content = getattr(delta, "content", "") if delta is not None else ""
                if content:
                    if output_tokens == 0:
                        ttft_us = (now - start) * 1_000_000.0
                    output_tokens += 1
    except Exception as exc:  # SDK carries HTTP/API failures here.
        status_code = 500
        error = str(exc)

    end = time.perf_counter()
    e2e_us = (end - start) * 1_000_000.0
    return {
        "request_id": request_id,
        "status_code": status_code,
        "ttft_us": int(ttft_us),
        "e2e_us": int(e2e_us),
        "output_tokens": output_tokens,
        "error": error,
    }


def main() -> int:
    args = parse_args()
    try:
        from openai import OpenAI
    except ImportError:
        print("openai package is required: python3 -m pip install openai", file=sys.stderr)
        return 2

    csv_path = Path(args.csv_output)
    csv_path.parent.mkdir(parents=True, exist_ok=True)

    client = OpenAI(base_url=args.base_url, api_key=args.api_key)
    results: list[dict[str, Any]] = []
    started = time.perf_counter()

    with ThreadPoolExecutor(max_workers=max(1, args.concurrency)) as pool:
        futures = []
        for request_id in range(args.requests):
            futures.append(pool.submit(run_one, client, args, request_id))
            if args.tick_ms > 0:
                time.sleep(args.tick_ms / 1000.0)
        for future in as_completed(futures):
            results.append(future.result())

    elapsed = max(time.perf_counter() - started, 1e-9)
    results.sort(key=lambda row: row["request_id"])

    with csv_path.open("w", newline="", encoding="utf-8") as fp:
        writer = csv.DictWriter(
            fp,
            fieldnames=["request_id", "status_code", "ttft_us", "e2e_us", "output_tokens", "error"],
        )
        writer.writeheader()
        writer.writerows(results)

    successes = [row for row in results if row["status_code"] == 200]
    ttfts = [float(row["ttft_us"]) for row in successes if row["ttft_us"]]
    e2es = [float(row["e2e_us"]) for row in successes]
    recv_tokens = sum(int(row["output_tokens"]) for row in successes)

    print(f"Total sent {len(results)}")
    print(f"Total received {len(successes)}")
    print(f"TTFT P50 {int(percentile(ttfts, 50)) if ttfts else 0}")
    print(f"E2E P50 {int(percentile(e2es, 50)) if e2es else 0}")
    print(f"Approx tok/s {recv_tokens / elapsed:.2f}")

    if len(successes) != len(results):
        failures = len(results) - len(successes)
        print(f"{failures} request(s) failed; see {csv_path}", file=sys.stderr)
        return 1
    if successes:
        print(f"Mean output tokens {statistics.mean(row['output_tokens'] for row in successes):.2f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
