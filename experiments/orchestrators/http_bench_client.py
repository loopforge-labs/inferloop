#!/usr/bin/env python3
"""Async HTTP benchmark client for OpenAI-compatible LLM servers (TRT-LLM, vLLM)."""
import argparse, asyncio, csv, json, math, os, random, sys, time
from pathlib import Path

try:
    import aiohttp
except ImportError:
    sys.exit("aiohttp not installed. Run: pip install aiohttp")


async def send_one(session, url, req_id, prompt_tokens, max_tokens, model):
    words = ["The", "quick", "brown", "fox", "jumps", "over", "lazy", "dog",
             "alpha", "beta", "gamma", "delta", "epsilon", "zeta", "eta",
             "theta", "iota", "kappa", "lambda", "mu", "nu", "xi", "pi"]
    prompt = " ".join(random.choices(words, k=max(8, prompt_tokens // 2)))

    payload = {
        "model": model,
        "messages": [{"role": "user", "content": prompt}],
        "max_tokens": max_tokens,
        "min_tokens": max_tokens,
        "temperature": 0,
        "stream": False,
    }

    submit_us = int(time.monotonic() * 1e6)
    t0 = time.monotonic()
    status_code = -1
    output_tokens = 0
    ttft_us = 0
    e2e_us = 0

    try:
        async with session.post(url, json=payload,
                                timeout=aiohttp.ClientTimeout(total=3600)) as resp:
            ttft_us = int((time.monotonic() - t0) * 1e6)
            body = await resp.text()
            e2e_us = int((time.monotonic() - t0) * 1e6)
            status_code = resp.status
            if resp.status == 200:
                data = json.loads(body)
                usage = data.get("usage", {})
                output_tokens = usage.get("completion_tokens", 0)
                prompt_tokens_actual = usage.get("prompt_tokens", prompt_tokens)
            else:
                print(f"  [req {req_id}] HTTP {resp.status}: {body[:200]}", file=sys.stderr)
    except asyncio.TimeoutError:
        e2e_us = int((time.monotonic() - t0) * 1e6)
        print(f"  [req {req_id}] timeout after {e2e_us/1e6:.1f}s", file=sys.stderr)
    except Exception as exc:
        e2e_us = int((time.monotonic() - t0) * 1e6)
        print(f"  [req {req_id}] error: {exc}", file=sys.stderr)

    return {
        "request_id": req_id,
        "status": status_code,
        "prompt_tokens": prompt_tokens,
        "output_tokens": output_tokens,
        "ttft_us": ttft_us,
        "e2e_us": e2e_us,
        "submit_us": submit_us,
    }


async def run_bench(url, total_requests, rate_rps, max_tokens, prompt_mean,
                    prompt_stddev, model, csv_path):
    tick_s = 1.0 / rate_rps if rate_rps > 0 else 0.0
    tasks = []
    connector = aiohttp.TCPConnector(limit=total_requests + 10, force_close=False)
    async with aiohttp.ClientSession(connector=connector) as session:
        t_start = time.monotonic()
        for i in range(total_requests):
            pt = max(8, int(random.gauss(prompt_mean, prompt_stddev)))
            tasks.append(asyncio.create_task(
                send_one(session, url, i, pt, max_tokens, model)))
            if tick_s > 0 and i < total_requests - 1:
                elapsed = time.monotonic() - t_start
                target = (i + 1) * tick_s
                if target > elapsed:
                    await asyncio.sleep(target - elapsed)

        results = await asyncio.gather(*tasks)

    results.sort(key=lambda r: r["request_id"])
    ok = [r for r in results if r["status"] == 200]
    fail = [r for r in results if r["status"] != 200]
    total_out = sum(r["output_tokens"] for r in ok)

    if ok:
        e2e_vals = sorted(r["e2e_us"] for r in ok)
        ttft_vals = sorted(r["ttft_us"] for r in ok)
        p50 = lambda v: v[len(v) // 2]
        p99 = lambda v: v[int(len(v) * 0.99)]
        max_e2e = max(r["e2e_us"] for r in ok) / 1e6
        tps = total_out / max_e2e if max_e2e > 0 else 0
    else:
        e2e_vals = ttft_vals = [0]
        tps = 0

    print(f"\n{'='*55}")
    print(f"  HTTP Benchmark Results")
    print(f"{'='*55}")
    print(f"  URL:            {url}")
    print(f"  Rate:           {rate_rps} rps")
    print(f"  Total:          {total_requests}")
    print(f"  OK:             {len(ok)}")
    print(f"  Failures:       {len(fail)}")
    print(f"  Output tokens:  {total_out}")
    print(f"  Approx tok/s:   {tps:.2f}")
    if ok:
        print(f"  TTFT P50:       {p50(ttft_vals)} us")
        print(f"  TTFT P99:       {p99(ttft_vals)} us")
        print(f"  E2E P50:        {p50(e2e_vals)} us")
        print(f"  E2E P99:        {p99(e2e_vals)} us")
    print(f"{'='*55}\n")

    with open(csv_path, "w", newline="") as fp:
        w = csv.DictWriter(fp, fieldnames=[
            "request_id", "status", "prompt_tokens", "output_tokens",
            "ttft_us", "e2e_us", "submit_us"])
        w.writeheader()
        w.writerows(results)
    print(f"CSV written to {csv_path}")

    return {"ok": len(ok), "fail": len(fail), "total_output_tokens": total_out,
            "approx_tok_s": round(tps, 2)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--url", required=True)
    ap.add_argument("--requests", type=int, default=200)
    ap.add_argument("--rate", type=float, default=30)
    ap.add_argument("--max-tokens", type=int, default=2048)
    ap.add_argument("--prompt-mean", type=int, default=256)
    ap.add_argument("--prompt-stddev", type=int, default=128)
    ap.add_argument("--model", default="qwen")
    ap.add_argument("--csv", default="results.csv")
    args = ap.parse_args()
    asyncio.run(run_bench(args.url, args.requests, args.rate, args.max_tokens,
                          args.prompt_mean, args.prompt_stddev, args.model, args.csv))


if __name__ == "__main__":
    main()
