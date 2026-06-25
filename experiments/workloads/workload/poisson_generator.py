from __future__ import annotations

import random
from dataclasses import dataclass
from typing import Iterable, List, Optional


@dataclass(frozen=True)
class PoissonSchedule:
    send_offsets_s: List[float]


def poisson_send_schedule(
    rate_rps: float,
    total_requests: int,
    seed: Optional[int] = None,
) -> PoissonSchedule:
    if rate_rps <= 0:
        raise ValueError("rate_rps must be > 0")
    if total_requests <= 0:
        raise ValueError("total_requests must be > 0")

    rng = random.Random(seed)
    t = 0.0
    offsets: List[float] = []
    for _ in range(total_requests):
        dt = rng.expovariate(rate_rps)
        t += dt
        offsets.append(t)
    return PoissonSchedule(send_offsets_s=offsets)


def poisson_offsets_iter(
    rate_rps: float,
    total_requests: int,
    rng: random.Random,
) -> Iterable[float]:
    if rate_rps <= 0:
        raise ValueError("rate_rps must be > 0")
    if total_requests <= 0:
        raise ValueError("total_requests must be > 0")
    t = 0.0
    for _ in range(total_requests):
        t += rng.expovariate(rate_rps)
        yield t
