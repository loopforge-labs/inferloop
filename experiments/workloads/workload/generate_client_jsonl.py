from __future__ import annotations

import argparse
import json
import random
from pathlib import Path

from workload.poisson_generator import poisson_send_schedule
from workload.token_sampling import make_default_token_sampler


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate OpenAI-compatible client workload JSONL.")
    parser.add_argument("--out", required=True, help="Output jsonl path.")
    parser.add_argument("--rate", type=float, required=True, help="Target request rate (req/s).")
    parser.add_argument("--total", type=int, required=True, help="Total number of requests.")
    parser.add_argument("--prompt-mean", type=int, default=256, help="Prompt tokens mean.")
    parser.add_argument("--prompt-stddev", type=int, default=64, help="Prompt tokens stddev.")
    parser.add_argument("--max-new-tokens", type=int, default=16, help="Max new tokens.")
    parser.add_argument("--seed", type=int, default=1, help="RNG seed.")
    args = parser.parse_args()

    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)

    rng = random.Random(args.seed)
    schedule = poisson_send_schedule(rate_rps=args.rate, total_requests=args.total, seed=args.seed)
    sampler = make_default_token_sampler(
        max_new_tokens=args.max_new_tokens,
        prompt_mean=args.prompt_mean,
        prompt_stddev=args.prompt_stddev,
    )

    with out_path.open("w", encoding="utf-8") as f:
        for i, send_t in enumerate(schedule.send_offsets_s):
            prompt_tokens, max_new_tokens = sampler.sample(rng)
            rec = {
                "id": i,
                "send_t_s": float(send_t),
                "prompt_tokens": int(prompt_tokens),
                "max_new_tokens": int(max_new_tokens),
            }
            f.write(json.dumps(rec, ensure_ascii=False) + "\n")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
