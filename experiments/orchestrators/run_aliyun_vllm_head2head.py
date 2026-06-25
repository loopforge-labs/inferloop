#!/usr/bin/env python3
"""
Run the vLLM side of the head-to-head experiment.

This script is intended to run on Machine C. It:
1. starts vLLM on Machine G1 over SSH;
2. starts the local gated proxy on Machine C;
3. drives a fixed-rate workload against the proxy;
4. writes raw per-request CSVs plus a summary CSV.

The workload uses fixed inter-arrival spacing to match the current
InferLoop client implementation, which is also rate-controlled by
tick_ms rather than replaying a Poisson trace.
"""

from __future__ import annotations

import argparse
import asyncio
import atexit
import csv
import json
import math
import os
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import urllib.request
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Sequence

from workload.token_sampling import make_default_token_sampler

try:
    from transformers import AutoTokenizer
except Exception:  # pragma: no cover - optional dependency at runtime
    AutoTokenizer = None


SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parents[2]

STATUS_OK = 0
STATUS_HTTP_FAIL = -1
STATUS_TIMEOUT = -2
STATUS_REQUEST_ERROR = -3
STATUS_REJECTED = -4

_SSH_CTL_DIR: str | None = None


def _ssh_ctl_dir() -> str:
    global _SSH_CTL_DIR
    if _SSH_CTL_DIR is None:
        _SSH_CTL_DIR = tempfile.mkdtemp(prefix="vllm_head2head_ssh_")
        atexit.register(lambda: shutil.rmtree(_SSH_CTL_DIR, ignore_errors=True))
    return _SSH_CTL_DIR


def _ssh_mux_opts() -> List[str]:
    d = _ssh_ctl_dir()
    return [
        "-o",
        f"ControlPath={d}/%h-%p",
        "-o",
        "ControlMaster=auto",
        "-o",
        "ControlPersist=600",
    ]


def run_local(cmd: Sequence[str], *, capture: bool = True, check: bool = True) -> subprocess.CompletedProcess:
    cp = subprocess.run(list(cmd), text=True, capture_output=capture, check=False)
    if cp.returncode != 0 and check:
        raise subprocess.CalledProcessError(cp.returncode, cmd, cp.stdout, cp.stderr)
    return cp


def ssh_base(ssh_key: Path, user: str, host: str) -> List[str]:
    return [
        "ssh",
        "-i",
        str(ssh_key),
        "-o",
        "StrictHostKeyChecking=no",
        "-o",
        "ServerAliveInterval=15",
        "-o",
        "ServerAliveCountMax=4",
        "-o",
        "ConnectTimeout=15",
        "-o",
        "TCPKeepAlive=yes",
        *_ssh_mux_opts(),
        f"{user}@{host}",
    ]


def ssh_run(
    ssh_key: Path,
    user: str,
    host: str,
    remote_cmd: str,
    *,
    capture: bool = True,
    check: bool = True,
    retries: int = 4,
) -> subprocess.CompletedProcess:
    delay_s = 2.0
    last_cp: Optional[subprocess.CompletedProcess] = None
    for attempt in range(retries):
        cp = run_local([*ssh_base(ssh_key, user, host), remote_cmd], capture=capture, check=False)
        last_cp = cp
        if cp.returncode == 0:
            return cp
        if cp.returncode == 255 and attempt < retries - 1:
            time.sleep(delay_s)
            delay_s = min(delay_s * 2.0, 15.0)
            continue
        break
    if check and last_cp is not None:
        raise subprocess.CalledProcessError(last_cp.returncode, last_cp.args, last_cp.stdout, last_cp.stderr)
    assert last_cp is not None
    return last_cp


def scp_from(ssh_key: Path, user: str, host: str, remote_path: str, local_path: Path) -> None:
    local_path.parent.mkdir(parents=True, exist_ok=True)
    run_local(
        [
            "scp",
            "-i",
            str(ssh_key),
            "-o",
            "StrictHostKeyChecking=no",
            *_ssh_mux_opts(),
            f"{user}@{host}:{remote_path}",
            str(local_path),
        ]
    )


def parse_rates(raw: str) -> List[int]:
    vals = [int(tok.strip()) for tok in raw.split(",") if tok.strip()]
    if not vals:
        raise ValueError("empty rates list")
    return vals


def nearest_rank_percentile(values: List[int], pct: float) -> int:
    if not values:
        return 0
    vals = sorted(values)
    idx = max(0, int((pct / 100.0) * len(vals) + 0.999999) - 1)
    return vals[min(idx, len(vals) - 1)]


def fetch_backend_metrics(metrics_url: str) -> Dict[str, float]:
    try:
        with urllib.request.urlopen(metrics_url, timeout=3) as resp:
            text = resp.read().decode("utf-8", errors="ignore")
    except Exception:
        return {}

    out: Dict[str, float] = {}
    for line in text.splitlines():
        if line.startswith("#"):
            continue
        parts = line.split()
        if len(parts) < 2:
            continue
        name, raw_val = parts[0], parts[-1]
        try:
            val = float(raw_val)
        except ValueError:
            continue
        if "num_preemptions_total" in name:
            out["num_preemptions_total"] = val
        elif "num_requests_waiting" in name and "total" not in name:
            out["num_requests_waiting"] = val
        elif "num_requests_running" in name and "total" not in name:
            out["num_requests_running"] = val
        elif "kv_cache_usage_perc" in name:
            out["kv_cache_usage_perc"] = val
    return out


def wait_http_ready(url: str, timeout_s: int) -> None:
    deadline = time.time() + timeout_s
    last_error = None
    while time.time() < deadline:
        try:
            with urllib.request.urlopen(url, timeout=3) as resp:
                if resp.status == 200:
                    return
        except Exception as exc:  # pragma: no cover - runtime only
            last_error = exc
        time.sleep(1.0)
    raise RuntimeError(f"{url} not ready within {timeout_s}s ({last_error})")


def remote_kill_vllm_stack(ssh_key: Path, user: str, host: str) -> None:
    ssh_run(
        ssh_key,
        user,
        host,
        "pkill -9 -f '[v]llm' 2>/dev/null || true; "
        "pkill -9 -f '[s]tart_vllm_server.sh' 2>/dev/null || true; "
        "pkill -9 -f '[c]ollect_vllm_metrics.py' 2>/dev/null || true; "
        "pkill -9 nvidia-smi 2>/dev/null || true",
        capture=True,
        check=False,
    )
    for _ in range(20):
        cp = ssh_run(
            ssh_key, user, host,
            "nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits 2>/dev/null | head -1",
            capture=True, check=False,
        )
        used_str = (cp.stdout or "9999").strip()
        try:
            if int(used_str) < 500:
                return
        except ValueError:
            pass
        time.sleep(2)
    print("[warn] GPU memory still in use after 40s, proceeding anyway", file=sys.stderr)


def remote_start_vllm(
    ssh_key: Path,
    user: str,
    host: str,
    repo_root: str,
    model_path: str,
    tokenizer: str,
    port: int,
    gpu_memory_utilization: float,
    max_model_len: int,
    extra_args: str,
    remote_log_path: str,
) -> None:
    remote_cmd = f"""bash -lc '
set -euo pipefail
mkdir -p "$(dirname {shlex.quote(remote_log_path)})"
cd {shlex.quote(repo_root)}
export WORK_ROOT={shlex.quote(repo_root)}
export VLLM_MODEL={shlex.quote(model_path)}
export VLLM_TOKENIZER={shlex.quote(tokenizer)}
export VLLM_PORT={port}
export VLLM_GPU_MEMORY_UTILIZATION={gpu_memory_utilization}
export VLLM_MAX_MODEL_LEN={max_model_len}
export VLLM_EXTRA_ARGS={shlex.quote(extra_args)}
nohup bash {shlex.quote(str(SCRIPT_DIR / "start_vllm_server.sh"))} > {shlex.quote(remote_log_path)} 2>&1 < /dev/null &
echo $!
'"""
    ssh_run(ssh_key, user, host, remote_cmd, capture=True, check=True)


def remote_latest_log(ssh_key: Path, user: str, host: str, pattern: str) -> str:
    remote_cmd = f"""python3 - <<'PY'
from pathlib import Path
matches = sorted(Path("/").glob({pattern.lstrip("/")!r}), key=lambda p: p.stat().st_mtime)
print(matches[-1] if matches else "")
PY"""
    cp = ssh_run(ssh_key, user, host, remote_cmd, capture=True, check=True)
    return cp.stdout.strip()


@dataclass
class WorkItem:
    request_id: int
    send_offset_s: float
    prompt_tokens_target: int
    prompt_tokens_realized: int
    prompt_text: str
    max_new_tokens: int


class PromptFactory:
    _VOCAB = (
        "the quick brown fox jumps over lazy dog a an is are was were be been "
        "have has had do does did will would shall should may might can could "
        "for and nor but or yet so if then else while until after before since "
        "about above across along among around at behind below beside between "
        "by during except from in inside into near of off on onto out outside "
        "through to toward under up with within without according also another "
        "because both each either every few first last many more most much "
        "neither next no not now number only other our own part per same "
        "several she some still such take than that their them these they this "
        "those three too two under us use very want water way we well what when "
        "where which who why work world year you your zero one four five six "
        "seven eight nine ten twenty hundred system process memory model token "
        "request response server client network data batch queue cache load "
    ).split()

    def __init__(self, tokenizer_path: str):
        self._tokenizer = None
        self._rng = __import__("random").Random(42)
        if tokenizer_path and AutoTokenizer is not None:
            try:
                self._tokenizer = AutoTokenizer.from_pretrained(tokenizer_path, trust_remote_code=True)
            except Exception:
                self._tokenizer = None

    def build(self, target_tokens: int) -> tuple[str, int]:
        target = max(1, int(target_tokens))
        words = [self._rng.choice(self._VOCAB) for _ in range(target * 2)]
        text = " ".join(words)

        if self._tokenizer is None:
            return text, target

        token_ids = self._tokenizer.encode(text, add_special_tokens=False)
        while len(token_ids) < target:
            words.extend([self._rng.choice(self._VOCAB) for _ in range(target)])
            text = " ".join(words)
            token_ids = self._tokenizer.encode(text, add_special_tokens=False)

        if len(token_ids) > target:
            token_ids = token_ids[:target]
            text = self._tokenizer.decode(token_ids, skip_special_tokens=True)

        realized = len(self._tokenizer.encode(text, add_special_tokens=False))
        return text, realized


def fixed_rate_offsets(rate_rps: int, total_requests: int) -> List[float]:
    interval_s = 1.0 / float(rate_rps)
    return [idx * interval_s for idx in range(total_requests)]


def tidal_rate_offsets(
    total_requests: int,
    base_tick_ms: int,
    tidal_period_ms: int,
    tidal_low_tick_ms: int,
    tidal_high_tick_ms: int,
) -> List[float]:
    if tidal_period_ms <= 0 or tidal_low_tick_ms <= 0 or tidal_high_tick_ms <= 0:
        rate_rps = max(1, int(round(1000.0 / float(max(1, base_tick_ms)))))
        return fixed_rate_offsets(rate_rps, total_requests)

    k_pi = 3.14159265358979323846
    low_tick_ms = min(tidal_low_tick_ms, tidal_high_tick_ms)
    high_tick_ms = max(tidal_low_tick_ms, tidal_high_tick_ms)
    offsets_s: List[float] = []
    elapsed_ms = 0.0
    for _ in range(total_requests):
        phase = (elapsed_ms % float(tidal_period_ms)) / float(tidal_period_ms)
        wave = 0.5 * (1.0 + math.sin((2.0 * k_pi * phase) - (k_pi / 2.0)))
        delay_ms = float(high_tick_ms) - wave * float(high_tick_ms - low_tick_ms)
        elapsed_ms += max(1.0, delay_ms)
        offsets_s.append(elapsed_ms / 1000.0)
    return offsets_s


def build_work_items(
    rate_rps: int,
    total_requests: int,
    prompt_mean: int,
    prompt_stddev: int,
    max_new_tokens: int,
    seed: int,
    prompt_factory: PromptFactory,
    tidal_period_ms: int,
    tidal_low_tick_ms: int,
    tidal_high_tick_ms: int,
) -> List[WorkItem]:
    import random

    rng = random.Random(seed)
    sampler = make_default_token_sampler(
        max_new_tokens=max_new_tokens,
        prompt_mean=prompt_mean,
        prompt_stddev=prompt_stddev,
    )
    base_tick_ms = max(1, int(round(1000.0 / float(rate_rps))))
    offsets = tidal_rate_offsets(
        total_requests=total_requests,
        base_tick_ms=base_tick_ms,
        tidal_period_ms=tidal_period_ms,
        tidal_low_tick_ms=tidal_low_tick_ms,
        tidal_high_tick_ms=tidal_high_tick_ms,
    )
    items: List[WorkItem] = []
    for idx, offset_s in enumerate(offsets, start=1):
        prompt_target, new_tokens = sampler.sample(rng)
        prompt_text, prompt_realized = prompt_factory.build(prompt_target)
        items.append(
            WorkItem(
                request_id=idx,
                send_offset_s=offset_s,
                prompt_tokens_target=prompt_target,
                prompt_tokens_realized=prompt_realized,
                prompt_text=prompt_text,
                max_new_tokens=new_tokens,
            )
        )
    return items


async def run_streaming_request(
    session: aiohttp.ClientSession,
    url: str,
    model_name: str,
    item: WorkItem,
) -> Dict[str, object]:
    import aiohttp

    payload = {
        "model": model_name,
        "messages": [{"role": "user", "content": item.prompt_text}],
        "temperature": 0.7,
        "max_tokens": item.max_new_tokens,
        "stream": True,
    }

    submit_ns = time.monotonic_ns()
    row: Dict[str, object] = {
        "request_id": item.request_id,
        "status": STATUS_REQUEST_ERROR,
        "http_status": 0,
        "submit_us": submit_ns // 1000,
        "prompt_tokens": item.prompt_tokens_realized,
        "ttft_us": 0,
        "e2e_us": 0,
        "error": "",
    }

    try:
        async with session.post(url, json=payload) as resp:
            row["http_status"] = resp.status
            if resp.status != 200:
                await resp.read()
                end_ns = time.monotonic_ns()
                row["e2e_us"] = (end_ns - submit_ns) // 1000
                if resp.status == 503:
                    row["status"] = STATUS_REJECTED
                elif resp.status == 504:
                    row["status"] = STATUS_TIMEOUT
                else:
                    row["status"] = STATUS_HTTP_FAIL
                return row

            buffer = b""
            first_token_us = 0
            async for chunk in resp.content.iter_chunked(4096):
                if not chunk:
                    continue
                buffer += chunk
                while b"\n" in buffer:
                    line, buffer = buffer.split(b"\n", 1)
                    line = line.strip()
                    if not line.startswith(b"data:"):
                        continue
                    data = line[5:].strip()
                    if data == b"[DONE]":
                        continue
                    try:
                        obj = json.loads(data)
                    except json.JSONDecodeError:
                        continue
                    choices = obj.get("choices") or []
                    if not choices:
                        continue
                    delta = choices[0].get("delta") or {}
                    content = delta.get("content")
                    if content and first_token_us == 0:
                        first_token_us = (time.monotonic_ns() - submit_ns) // 1000

            end_ns = time.monotonic_ns()
            row["status"] = STATUS_OK
            row["ttft_us"] = first_token_us
            row["e2e_us"] = (end_ns - submit_ns) // 1000
            return row
    except asyncio.TimeoutError:
        end_ns = time.monotonic_ns()
        row["status"] = STATUS_TIMEOUT
        row["e2e_us"] = (end_ns - submit_ns) // 1000
        row["error"] = "client_timeout"
        return row
    except Exception as exc:  # pragma: no cover - runtime only
        end_ns = time.monotonic_ns()
        row["status"] = STATUS_REQUEST_ERROR
        row["e2e_us"] = (end_ns - submit_ns) // 1000
        row["error"] = str(exc)
        return row


async def execute_workload(
    base_url: str,
    model_name: str,
    items: List[WorkItem],
) -> List[Dict[str, object]]:
    import aiohttp

    start_ns = time.monotonic_ns()
    timeout = aiohttp.ClientTimeout(total=None, sock_connect=10, sock_read=None)
    async with aiohttp.ClientSession(timeout=timeout) as session:
        tasks = []
        for item in items:
            async def _task(work_item: WorkItem = item) -> Dict[str, object]:
                target_ns = start_ns + int(work_item.send_offset_s * 1_000_000_000)
                while True:
                    now_ns = time.monotonic_ns()
                    if now_ns >= target_ns:
                        break
                    await asyncio.sleep(min((target_ns - now_ns) / 1_000_000_000.0, 0.05))
                return await run_streaming_request(
                    session,
                    f"{base_url}/v1/chat/completions",
                    model_name,
                    work_item,
                )

            tasks.append(asyncio.create_task(_task()))
        rows = await asyncio.gather(*tasks)
    rows.sort(key=lambda row: int(row["request_id"]))
    return rows


def summarize_results(rows: List[Dict[str, object]], preempt_delta: int) -> Dict[str, int]:
    total = len(rows)
    ok_rows = [r for r in rows if int(r["status"]) == STATUS_OK]
    ttfts = [int(r["ttft_us"]) for r in ok_rows if int(r["ttft_us"]) > 0]
    e2es = [int(r["e2e_us"]) for r in ok_rows if int(r["e2e_us"]) > 0]
    rejected = sum(1 for r in rows if int(r["status"]) == STATUS_REJECTED)
    timeout_failures = sum(1 for r in rows if int(r["status"]) == STATUS_TIMEOUT)
    request_errors = sum(1 for r in rows if int(r["status"]) == STATUS_REQUEST_ERROR)
    http_failures = sum(1 for r in rows if int(r["status"]) == STATUS_HTTP_FAIL)
    failures = total - len(ok_rows)
    return {
        "total": total,
        "ok": len(ok_rows),
        "failures": failures,
        "rejected_503": rejected,
        "http_failures": http_failures,
        "timeout_failures": timeout_failures,
        "request_errors": request_errors,
        "preempted": max(0, preempt_delta),
        "ttft_p50_us": nearest_rank_percentile(ttfts, 50.0),
        "ttft_p99_us": nearest_rank_percentile(ttfts, 99.0),
        "ttft_p999_us": nearest_rank_percentile(ttfts, 99.9),
        "e2e_p50_us": nearest_rank_percentile(e2es, 50.0),
        "e2e_p99_us": nearest_rank_percentile(e2es, 99.0),
        "e2e_p999_us": nearest_rank_percentile(e2es, 99.9),
    }


def write_raw_csv(path: Path, rows: List[Dict[str, object]]) -> None:
    with path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(
            f,
            fieldnames=[
                "request_id",
                "status",
                "http_status",
                "submit_us",
                "prompt_tokens",
                "ttft_us",
                "e2e_us",
                "error",
            ],
        )
        writer.writeheader()
        for row in rows:
            writer.writerow(row)


def stop_process(proc: subprocess.Popen[bytes] | subprocess.Popen[str] | None) -> None:
    if proc is None or proc.poll() is not None:
        return
    proc.terminate()
    try:
        proc.wait(timeout=10)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait(timeout=5)


def main() -> int:
    parser = argparse.ArgumentParser(description="Run vLLM + gated-proxy head-to-head sweep from Machine C.")
    parser.add_argument("--ssh-key", required=True)
    parser.add_argument("--ssh-user", default="ubuntu")
    parser.add_argument("--server-host", required=True, help="GPU host (Machine G1).")
    parser.add_argument("--server-private-ip", required=True, help="Private IP used by Machine C to reach vLLM.")
    parser.add_argument("--repo-root", default="/home/ubuntu/inferloop")
    parser.add_argument("--model-path", required=True)
    parser.add_argument("--tokenizer", required=True)
    parser.add_argument("--rates", default="10,30")
    parser.add_argument("--requests-per-rate", type=int, default=24)
    parser.add_argument("--prompt-mean", type=int, default=64)
    parser.add_argument("--prompt-stddev", type=int, default=32)
    parser.add_argument("--max-new-tokens", type=int, default=128)
    parser.add_argument("--request-timeout-s", type=float, default=30.0)
    parser.add_argument("--tidal-period-ms", type=int, default=0)
    parser.add_argument("--tidal-low-tick-ms", type=int, default=0)
    parser.add_argument("--tidal-high-tick-ms", type=int, default=0)
    parser.add_argument("--kv-threshold", type=float, default=0.85)
    parser.add_argument("--max-waiting", type=int, default=32)
    parser.add_argument("--warmup-requests", type=int, default=2)
    parser.add_argument("--warmup-rate", type=int, default=5)
    parser.add_argument("--startup-timeout-s", type=int, default=900)
    parser.add_argument("--gpu-memory-utilization", type=float, default=0.90)
    parser.add_argument("--max-model-len", type=int, default=4096)
    parser.add_argument("--vllm-port", type=int, default=8000)
    parser.add_argument("--proxy-port", type=int, default=8100)
    parser.add_argument("--extra-args", default="--enforce-eager")
    parser.add_argument("--seed-base", type=int, default=1)
    parser.add_argument("--out-dir", required=True)
    args = parser.parse_args()

    import aiohttp  # noqa: F401

    ssh_key = Path(args.ssh_key).expanduser().resolve()
    out_dir = Path(args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    rates = parse_rates(args.rates)

    prompt_factory = PromptFactory(args.tokenizer)
    model_name = args.model_path
    backend_url = f"http://{args.server_private_ip}:{args.vllm_port}"
    proxy_url = f"http://127.0.0.1:{args.proxy_port}"
    proxy_log_path = out_dir / "gated_proxy_decisions.csv"
    proxy_stdout = (out_dir / "gated_proxy.stdout.log").open("w", encoding="utf-8")
    proxy_stderr = (out_dir / "gated_proxy.stderr.log").open("w", encoding="utf-8")

    remote_vllm_stack_log = f"{args.repo_root}/out/experiments/tmp_vllm_server_stdout.log"

    remote_kill_vllm_stack(ssh_key, args.ssh_user, args.server_host)

    proxy_proc = None
    try:
        remote_start_vllm(
            ssh_key=ssh_key,
            user=args.ssh_user,
            host=args.server_host,
            repo_root=args.repo_root,
            model_path=args.model_path,
            tokenizer=args.tokenizer,
            port=args.vllm_port,
            gpu_memory_utilization=args.gpu_memory_utilization,
            max_model_len=args.max_model_len,
            extra_args=args.extra_args,
            remote_log_path=remote_vllm_stack_log,
        )
        wait_http_ready(f"{backend_url}/v1/models", args.startup_timeout_s)

        proxy_proc = subprocess.Popen(
            [
                sys.executable,
                str(SCRIPT_DIR / "vllm_gated_proxy.py"),
                "--backend-url",
                backend_url,
                "--listen-host",
                "127.0.0.1",
                "--listen-port",
                str(args.proxy_port),
                "--kv-threshold",
                str(args.kv_threshold),
                "--max-waiting",
                str(args.max_waiting),
                "--request-timeout-s",
                str(args.request_timeout_s),
                "--log",
                str(proxy_log_path),
            ],
            stdout=proxy_stdout,
            stderr=proxy_stderr,
        )
        wait_http_ready(f"{proxy_url}/v1/models", 30)

        summary_path = out_dir / "vllm_sweep_summary.csv"
        with summary_path.open("w", encoding="utf-8", newline="") as sf:
            writer = csv.writer(sf)
            writer.writerow(
                [
                    "rate_rps",
                    "total",
                    "ok",
                    "failures",
                    "rejected_503",
                    "http_failures",
                    "timeout_failures",
                    "request_errors",
                    "preempted",
                    "ttft_p50_us",
                    "ttft_p99_us",
                    "ttft_p999_us",
                    "e2e_p50_us",
                    "e2e_p99_us",
                    "e2e_p999_us",
                ]
            )

            if args.warmup_requests > 0:
                warmup_items = build_work_items(
                    rate_rps=args.warmup_rate,
                    total_requests=args.warmup_requests,
                    prompt_mean=args.prompt_mean,
                    prompt_stddev=args.prompt_stddev,
                    max_new_tokens=args.max_new_tokens,
                    seed=args.seed_base,
                    prompt_factory=prompt_factory,
                    tidal_period_ms=args.tidal_period_ms,
                    tidal_low_tick_ms=args.tidal_low_tick_ms,
                    tidal_high_tick_ms=args.tidal_high_tick_ms,
                )
                asyncio.run(execute_workload(proxy_url, model_name, warmup_items))
                time.sleep(1.0)

            for idx, rate in enumerate(rates):
                before = fetch_backend_metrics(f"{backend_url}/metrics")
                rows = asyncio.run(
                    execute_workload(
                        proxy_url,
                        model_name,
                        build_work_items(
                            rate_rps=rate,
                            total_requests=args.requests_per_rate,
                            prompt_mean=args.prompt_mean,
                            prompt_stddev=args.prompt_stddev,
                            max_new_tokens=args.max_new_tokens,
                            seed=args.seed_base + idx + 1,
                            prompt_factory=prompt_factory,
                            tidal_period_ms=args.tidal_period_ms,
                            tidal_low_tick_ms=args.tidal_low_tick_ms,
                            tidal_high_tick_ms=args.tidal_high_tick_ms,
                        ),
                    )
                )
                time.sleep(1.0)
                after = fetch_backend_metrics(f"{backend_url}/metrics")
                preempt_delta = int(after.get("num_preemptions_total", 0.0) - before.get("num_preemptions_total", 0.0))

                raw_csv = out_dir / f"vllm_raw_rate_{rate}.csv"
                write_raw_csv(raw_csv, rows)
                summary = summarize_results(rows, preempt_delta)
                writer.writerow(
                    [
                        rate,
                        summary["total"],
                        summary["ok"],
                        summary["failures"],
                        summary["rejected_503"],
                        summary["http_failures"],
                        summary["timeout_failures"],
                        summary["request_errors"],
                        summary["preempted"],
                        summary["ttft_p50_us"],
                        summary["ttft_p99_us"],
                        summary["ttft_p999_us"],
                        summary["e2e_p50_us"],
                        summary["e2e_p99_us"],
                        summary["e2e_p999_us"],
                    ]
                )
                sf.flush()
                print(
                    f"[done] rate={rate} ok={summary['ok']} failures={summary['failures']} "
                    f"reject={summary['rejected_503']} timeout={summary['timeout_failures']} "
                    f"ttft_p99={summary['ttft_p99_us']}us e2e_p99={summary['e2e_p99_us']}us"
                )

        try:
            latest_server_log = remote_latest_log(
                ssh_key,
                args.ssh_user,
                args.server_host,
                f"{args.repo_root}/log/vllm_server_*.log",
            )
            if latest_server_log:
                scp_from(ssh_key, args.ssh_user, args.server_host, latest_server_log, out_dir / "vllm_server.log")
        except Exception:
            pass
        try:
            scp_from(ssh_key, args.ssh_user, args.server_host, remote_vllm_stack_log, out_dir / "vllm_launcher.log")
        except Exception:
            pass

        print(f"[ok] summary written: {summary_path}")
        return 0
    finally:
        stop_process(proxy_proc)
        proxy_stdout.close()
        proxy_stderr.close()
        remote_kill_vllm_stack(ssh_key, args.ssh_user, args.server_host)


if __name__ == "__main__":
    raise SystemExit(main())
