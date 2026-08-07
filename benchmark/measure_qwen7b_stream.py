#!/usr/bin/env python3
"""Measure streamed Qwen2.5-7B generation without external dependencies."""

import argparse
import json
import statistics
import time
import urllib.request
from pathlib import Path


def post_stream(url: str, body: dict):
    request = urllib.request.Request(
        url,
        data=json.dumps(body).encode(),
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    return urllib.request.urlopen(request, timeout=900)


def measure_inferloop(url: str, model: str, prompt: str, max_tokens: int) -> dict:
    started = time.perf_counter_ns()
    content_times = []
    content = []
    with post_stream(
        url,
        {
            "model": model,
            "messages": [{"role": "user", "content": prompt}],
            "max_tokens": max_tokens,
            "temperature": 0,
            "stream": True,
        },
    ) as response:
        for raw_line in response:
            line = raw_line.decode().strip()
            if not line.startswith("data: ") or line == "data: [DONE]":
                continue
            event = json.loads(line[6:])
            delta = event["choices"][0].get("delta", {})
            if "content" in delta:
                content_times.append(time.perf_counter_ns())
                content.append(delta["content"])
    finished = time.perf_counter_ns()
    if not content_times:
        raise RuntimeError("InferLoop stream returned no content tokens")
    token_count = len(content_times)
    decode_seconds = max((content_times[-1] - content_times[0]) / 1e9, 1e-9)
    return {
        "_first_content_ns": content_times[0],
        "_last_content_ns": content_times[-1],
        "ttft_ms": (content_times[0] - started) / 1e6,
        "wall_ms": (finished - started) / 1e6,
        "completion_tokens": token_count,
        "decode_tokens_per_sec": (token_count - 1) / decode_seconds
        if token_count > 1
        else 0.0,
        "response": "".join(content),
    }


def measure_ollama(url: str, model: str, prompt: str, max_tokens: int) -> dict:
    started = time.perf_counter_ns()
    content_times = []
    content = []
    final_event = None
    with post_stream(
        url,
        {
            "model": model,
            "messages": [{"role": "user", "content": prompt}],
            "stream": True,
            "options": {
                "temperature": 0,
                "num_ctx": 2048,
                "num_predict": max_tokens,
                "num_thread": 8,
                "num_gpu": 0,
                "seed": 0,
            },
        },
    ) as response:
        for raw_line in response:
            event = json.loads(raw_line)
            piece = event.get("message", {}).get("content", "")
            if piece:
                content_times.append(time.perf_counter_ns())
                content.append(piece)
            if event.get("done"):
                final_event = event
    finished = time.perf_counter_ns()
    if not content_times or final_event is None:
        raise RuntimeError("Ollama stream did not complete")
    eval_count = int(final_event.get("eval_count", 0))
    eval_duration = int(final_event.get("eval_duration", 0))
    decode_seconds = max((content_times[-1] - content_times[0]) / 1e9, 1e-9)
    return {
        "_first_content_ns": content_times[0],
        "_last_content_ns": content_times[-1],
        "ttft_ms": (content_times[0] - started) / 1e6,
        "wall_ms": (finished - started) / 1e6,
        "completion_tokens": len(content_times),
        "decode_tokens_per_sec": (len(content_times) - 1) / decode_seconds
        if len(content_times) > 1
        else 0.0,
        "engine_eval_count": eval_count,
        "engine_decode_tokens_per_sec": eval_count / (eval_duration / 1e9)
        if eval_count and eval_duration
        else 0.0,
        "prompt_eval_count": final_event.get("prompt_eval_count"),
        "prompt_eval_duration_ns": final_event.get("prompt_eval_duration"),
        "eval_duration_ns": eval_duration,
        "load_duration_ns": final_event.get("load_duration"),
        "response": "".join(content),
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--engine", choices=("inferloop", "ollama"), required=True)
    parser.add_argument("--url", required=True)
    parser.add_argument("--model", required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--warmup", type=int, default=1)
    parser.add_argument("--max-tokens", type=int, default=32)
    parser.add_argument(
        "--prompt",
        default="Explain in one sentence why deterministic memory limits matter for edge AI.",
    )
    args = parser.parse_args()

    measure = measure_inferloop if args.engine == "inferloop" else measure_ollama
    # KV-cache busting: ollama keeps the prompt KV cache across requests, so a
    # repeated prompt would be answered mostly from cache (~100 ms TTFT) instead
    # of a real prefill. Use a distinct warmup prompt and a leading nonce per
    # measured run so no request can reuse another request's cached prefix.
    warmup_prompt = f"Warmup probe: {args.prompt}"
    measure(args.url, args.model, warmup_prompt, args.max_tokens)

    run_prompts = [f"Run {i}: {args.prompt}" for i in range(args.runs)]
    runs = [
        measure(args.url, args.model, prompt, args.max_tokens)
        for prompt in run_prompts
    ]
    public_runs = [
        {key: value for key, value in run.items() if not key.startswith("_")}
        for run in runs
    ]
    result = {
        "engine": args.engine,
        "model": args.model,
        "prompt": args.prompt,
        "max_tokens": args.max_tokens,
        "warmup_runs": args.warmup,
        "measured_runs": args.runs,
        "ttft_ms_median": statistics.median(run["ttft_ms"] for run in runs),
        "decode_tokens_per_sec_median": statistics.median(
            run["decode_tokens_per_sec"] for run in runs
        ),
        "runs": public_runs,
    }
    args.output.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n")
    print(json.dumps(result, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
