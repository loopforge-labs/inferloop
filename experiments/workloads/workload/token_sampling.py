from __future__ import annotations

import math
import random
from dataclasses import dataclass
from typing import Optional, Tuple


@dataclass(frozen=True)
class TokenSampler:
    prompt_mean: int
    prompt_stddev: int
    max_new_tokens: int
    min_prompt_tokens: int = 1
    min_new_tokens: int = 1

    def sample(self, rng: random.Random) -> Tuple[int, int]:
        prompt = _sample_nonnegative_normal_int(
            rng,
            mean=self.prompt_mean,
            stddev=self.prompt_stddev,
            minimum=self.min_prompt_tokens,
        )
        new_tokens = max(self.min_new_tokens, int(self.max_new_tokens))
        return prompt, new_tokens


def _sample_nonnegative_normal_int(
    rng: random.Random,
    mean: int,
    stddev: int,
    minimum: int,
) -> int:
    if minimum < 0:
        raise ValueError("minimum must be >= 0")
    if stddev <= 0:
        return max(minimum, int(mean))

    x = rng.gauss(mu=float(mean), sigma=float(stddev))
    if math.isnan(x) or math.isinf(x):
        return max(minimum, int(mean))
    return max(minimum, int(round(x)))


def make_default_token_sampler(
    max_new_tokens: int,
    prompt_mean: int,
    prompt_stddev: int,
    min_prompt_tokens: int = 1,
) -> TokenSampler:
    return TokenSampler(
        prompt_mean=prompt_mean,
        prompt_stddev=prompt_stddev,
        max_new_tokens=max_new_tokens,
        min_prompt_tokens=min_prompt_tokens,
    )
