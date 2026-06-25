#!/usr/bin/env python3
"""
TRT-LLM official server baseline sweep.

Starts trtllm-serve on G1 with the SAME TRT engine used by InferLoop,
runs a fixed-rate workload via OpenAI-compatible /v1/completions,
and measures TTFT, E2E, and error rates.

No admission proxy — raw server behavior under overload.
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
import subprocess
import sys
import tempfile
import time
import urllib.request
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Sequence

try:
    from transformers import AutoTokenizer
except Exception:
    AutoTokenizer = None

try:
    import aiohttp
except ImportError:
    aiohttp = None

SCRIPT_DIR = Path(__file__).resolve().parent

STATUS_OK = 0
STATUS_HTTP_FAIL = -1
STATUS_TIMEOUT = -2
STATUS_REQUEST_ERROR = -3

_SSH_CTL_DIR: str | None = None


def _ssh_ctl_dir() -> str:
    global _SSH_CTL_DIR
    if _SSH_CTL_DIR is None:
        _SSH_CTL_DIR = tempfile.mkdtemp(prefix="trtllm_baseline_ssh_")
        atexit.register(lambda: shutil.rmtree(_SSH_CTL_DIR, ignore_errors=True))
    return _SSH_CTL_DIR


def _ssh_mux_opts() -> List[str]:
    d = _ssh_ctl_dir()
    return [
        "-o", f"ControlPath={d}/%h-%p",
        "-o", "ControlMaster=auto",
        "-o", "ControlPersist=600",
    ]


def run_local(cmd, *, capture=True, check=True):
    cp = subprocess.run(list(cmd), text=True, capture_output=capture, check=False)
    if cp.returncode != 0 and check:
        raise subprocess.CalledProcessError(cp.returncode, cmd, cp.stdout, cp.stderr)
    return cp


def ssh_base(ssh_key, user, host):
    return [
        "ssh", "-i", str(ssh_key),
        "-o", "StrictHostKeyChecking=no",
        "-o", "ServerAliveInterval=15",
        "-o", "ServerAliveCountMax=4",
        "-o", "ConnectTimeout=15",
        "-o", "TCPKeepAlive=yes",
        *_ssh_mux_opts(),
        f"{user}@{host}",
    ]


def ssh_run(ssh_key, user, host, remote_cmd, *, capture=True, check=True, retries=5, retry_delay=3.0):
    for attempt in range(retries):
        cp = run_local([*ssh_base(ssh_key, user, host), remote_cmd], capture=capture, check=False)
        if cp.returncode == 0:
            return cp
        if cp.returncode == 255 and attempt < retries - 1:
            print(f"[ssh] retry {attempt+1}/{retries} to {host}", file=sys.stderr)
            time.sleep(retry_delay)
            retry_delay = min(retry_delay * 2, 30.0)
            continue
        if check:
            raise subprocess.CalledProcessError(cp.returncode, cp.args, cp.stdout, cp.stderr)
        return cp
    return cp


def scp_from(ssh_key, user, host, remote_path, local_path):
    Path(local_path).parent.mkdir(parents=True, exist_ok=True)
    run_local(["scp", "-i", str(ssh_key), "-o", "StrictHostKeyChecking=no",
               *_ssh_mux_opts(), f"{user}@{host}:{remote_path}", str(local_path)])


def remote_kill_trtllm(ssh_key, user, host):
    ssh_run(ssh_key, user, host,
            "ps -eo pid,args | grep '[t]rtllm-serve' | awk '{print $1}' | xargs -r kill -9 2>/dev/null; "
            "ps -eo pid,args | grep '[t]ensorrt_llm' | awk '{print $1}' | xargs -r kill -9 2>/dev/null; true",
            capture=True, check=False)
    for _ in range(20):
        cp = ssh_run(ssh_key, user, host,
                     "nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits 2>/dev/null || echo 9999",
                     capture=True, check=False)
        used = cp.stdout.strip().split("\n")[0].strip()
        try:
            if int(used) < 500:
                return
        except ValueError:
            pass
        time.sleep(2)
    print("[warn] GPU memory still in use after 40s, proceeding anyway", file=sys.stderr)


def remote_start_trtllm(ssh_key, user, host, engine_dir, tokenizer_path,
                         port, kv_fraction, max_batch_size, remote_log_path):
    remote_cmd = f"""bash -c '
VENV=$HOME/inferloop/.venv-trtllm312
export PATH=$VENV/bin:$HOME/python312/bin:$PATH
export LD_LIBRARY_PATH=$VENV/lib/python3.12/site-packages/tensorrt_libs:$VENV/lib/python3.12/site-packages/tensorrt_llm/libs:$VENV/lib/python3.12/site-packages/nvidia/cuda_runtime/lib:$VENV/lib/python3.12/site-packages/nvidia/cublas/lib:$VENV/lib/python3.12/site-packages/nvidia/cudnn/lib:$VENV/lib/python3.12/site-packages/nvidia/cu13/lib:$HOME/python312/lib:${{LD_LIBRARY_PATH:-}}
export HF_HUB_OFFLINE=1
export TRANSFORMERS_OFFLINE=1
export CUDA_VISIBLE_DEVICES=0
mkdir -p "$(dirname {shlex.quote(remote_log_path)})"
nohup trtllm-serve serve {shlex.quote(engine_dir)} \
    --backend tensorrt \
    --tokenizer {shlex.quote(tokenizer_path)} \
    --host 0.0.0.0 --port {port} \
    --max_batch_size {max_batch_size} \
    --kv_cache_free_gpu_memory_fraction {kv_fraction} \
    > {shlex.quote(remote_log_path)} 2>&1 < /dev/null &
echo $!
'"""
    ssh_run(ssh_key, user, host, remote_cmd, capture=True, check=True)


def remote_start_gpu_monitor(ssh_key, user, host, remote_csv_path, interval=1):
    remote_cmd = f"""python3 - <<'PY'
import subprocess, pathlib
csv_path = {remote_csv_path!r}
pathlib.Path(csv_path).parent.mkdir(parents=True, exist_ok=True)
subprocess.run(["pkill", "nvidia-smi"], capture_output=True)
p = subprocess.Popen(
    ["nvidia-smi",
     "--query-gpu=timestamp,utilization.gpu,utilization.memory,memory.used,memory.total,power.draw",
     "--format=csv,noheader,nounits", "-l", "{interval}"],
    stdout=open(csv_path, "w"), stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL,
    start_new_session=True)
print(p.pid)
PY"""
    cp = ssh_run(ssh_key, user, host, remote_cmd, capture=True, check=False)
    pid = cp.stdout.strip().splitlines()[-1] if cp.stdout.strip() else "?"
    print(f"[gpu-monitor] started on {host}, pid={pid}")


def remote_stop_gpu_monitor(ssh_key, user, host):
    ssh_run(ssh_key, user, host, "pkill nvidia-smi 2>/dev/null; true", capture=True, check=False)


def wait_http_ready(url, timeout_s):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        try:
            req = urllib.request.Request(url, method="GET")
            with urllib.request.urlopen(req, timeout=5) as resp:
                if resp.status == 200:
                    return
        except Exception:
            pass
        time.sleep(2)
    raise RuntimeError(f"HTTP endpoint {url} not ready within {timeout_s}s")


def parse_rates(raw):
    return [int(t.strip()) for t in raw.split(",") if t.strip()]


def pct(values, p):
    if not values:
        return 0
    v = sorted(values)
    idx = max(0, int((p / 100.0) * len(v) + 0.999999) - 1)
    return v[min(idx, len(v) - 1)]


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


class PromptFactory:
    def __init__(self, tokenizer_path):
        self._tokenizer = None
        self._rng = __import__("random").Random(42)
        if tokenizer_path and AutoTokenizer is not None:
            try:
                self._tokenizer = AutoTokenizer.from_pretrained(tokenizer_path, trust_remote_code=True)
            except Exception:
                pass

    def build(self, target_tokens):
        target = max(1, int(target_tokens))
        words = [self._rng.choice(_VOCAB) for _ in range(target * 2)]
        text = " ".join(words)
        if self._tokenizer is None:
            return text, target
        ids = self._tokenizer.encode(text, add_special_tokens=False)
        while len(ids) < target:
            words.extend([self._rng.choice(_VOCAB) for _ in range(target)])
            text = " ".join(words)
            ids = self._tokenizer.encode(text, add_special_tokens=False)
        if len(ids) > target:
            ids = ids[:target]
            text = self._tokenizer.decode(ids, skip_special_tokens=True)
        return text, len(self._tokenizer.encode(text, add_special_tokens=False))


@dataclass
class WorkItem:
    request_id: int
    send_offset_s: float
    prompt_text: str
    prompt_tokens: int
    max_new_tokens: int


def build_work_items(rate_rps, total, prompt_mean, prompt_stddev, max_new_tokens, seed, factory):
    rng = __import__("random").Random(seed)
    interval = 1.0 / float(rate_rps)
    items = []
    for i in range(total):
        target = max(1, int(rng.gauss(prompt_mean, prompt_stddev)))
        text, realized = factory.build(target)
        items.append(WorkItem(i, i * interval, text, realized, max_new_tokens))
    return items


async def execute_workload(server_url, model_name, items, request_timeout_s):
    import aiohttp
    results = []
    start_wall = asyncio.get_event_loop().time()

    async def send_one(session, item):
        target_time = start_wall + item.send_offset_s
        now = asyncio.get_event_loop().time()
        if target_time > now:
            await asyncio.sleep(target_time - now)

        payload = {
            "model": model_name,
            "prompt": item.prompt_text,
            "max_tokens": item.max_new_tokens,
            "stream": True,
        }
        t_send = time.monotonic_ns()
        t_first_token = 0
        t_done = 0
        status = STATUS_OK
        output_tokens = 0

        try:
            async with session.post(
                f"{server_url}/v1/completions",
                json=payload,
                timeout=aiohttp.ClientTimeout(total=request_timeout_s),
            ) as resp:
                if resp.status != 200:
                    status = STATUS_HTTP_FAIL
                    t_done = time.monotonic_ns()
                else:
                    async for line in resp.content:
                        text = line.decode("utf-8", errors="ignore").strip()
                        if not text or text == "data: [DONE]":
                            continue
                        if text.startswith("data: "):
                            if t_first_token == 0:
                                t_first_token = time.monotonic_ns()
                            output_tokens += 1
                    t_done = time.monotonic_ns()
        except asyncio.TimeoutError:
            status = STATUS_TIMEOUT
            t_done = time.monotonic_ns()
        except Exception:
            status = STATUS_REQUEST_ERROR
            t_done = time.monotonic_ns()

        if t_first_token == 0:
            t_first_token = t_done

        results.append({
            "request_id": item.request_id,
            "status": status,
            "prompt_tokens": item.prompt_tokens,
            "output_tokens": output_tokens,
            "ttft_us": (t_first_token - t_send) // 1000,
            "e2e_us": (t_done - t_send) // 1000,
        })

    connector = aiohttp.TCPConnector(limit=500, limit_per_host=500)
    async with aiohttp.ClientSession(connector=connector) as session:
        tasks = [send_one(session, item) for item in items]
        await asyncio.gather(*tasks)

    return results


def summarize(rows):
    total = len(rows)
    ok_rows = [r for r in rows if r["status"] == STATUS_OK]
    failures = total - len(ok_rows)
    http_fail = sum(1 for r in rows if r["status"] == STATUS_HTTP_FAIL)
    timeout_fail = sum(1 for r in rows if r["status"] == STATUS_TIMEOUT)
    req_err = sum(1 for r in rows if r["status"] == STATUS_REQUEST_ERROR)
    ttfts = [r["ttft_us"] for r in ok_rows if r["ttft_us"] > 0]
    e2es = [r["e2e_us"] for r in ok_rows if r["e2e_us"] > 0]
    return {
        "total": total, "ok": len(ok_rows), "failures": failures,
        "http_failures": http_fail, "timeout_failures": timeout_fail,
        "request_errors": req_err,
        "ttft_p50_us": pct(ttfts, 50), "ttft_p99_us": pct(ttfts, 99), "ttft_p999_us": pct(ttfts, 99.9),
        "e2e_p50_us": pct(e2es, 50), "e2e_p99_us": pct(e2es, 99), "e2e_p999_us": pct(e2es, 99.9),
    }


def main():
    parser = argparse.ArgumentParser(description="TRT-LLM official server baseline sweep.")
    parser.add_argument("--ssh-key", required=True)
    parser.add_argument("--ssh-user", default="ubuntu")
    parser.add_argument("--server-host", required=True)
    parser.add_argument("--server-private-ip", required=True)
    parser.add_argument("--engine-dir", required=True)
    parser.add_argument("--tokenizer-path", required=True)
    parser.add_argument("--port", type=int, default=8000)
    parser.add_argument("--kv-fraction", type=float, default=0.85)
    parser.add_argument("--max-batch-size", type=int, default=32)
    parser.add_argument("--rates", default="5,10,15,20")
    parser.add_argument("--requests-per-rate", type=int, default=60)
    parser.add_argument("--prompt-mean", type=int, default=64)
    parser.add_argument("--prompt-stddev", type=int, default=32)
    parser.add_argument("--max-new-tokens", type=int, default=128)
    parser.add_argument("--request-timeout-s", type=float, default=600)
    parser.add_argument("--warmup-requests", type=int, default=3)
    parser.add_argument("--warmup-rate", type=int, default=2)
    parser.add_argument("--startup-timeout-s", type=int, default=120)
    parser.add_argument("--out-dir", required=True)
    args = parser.parse_args()

    ssh_key = Path(args.ssh_key).expanduser().resolve()
    out_dir = Path(args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    rates = parse_rates(args.rates)

    factory = PromptFactory(args.tokenizer_path)
    model_name = "qwen"
    server_url = f"http://{args.server_private_ip}:{args.port}"
    remote_log = "/tmp/trtllm_serve.log"

    remote_kill_trtllm(ssh_key, args.ssh_user, args.server_host)

    try:
        remote_start_trtllm(
            ssh_key, args.ssh_user, args.server_host,
            args.engine_dir, args.tokenizer_path, args.port,
            args.kv_fraction, args.max_batch_size, remote_log,
        )
        print(f"[startup] waiting for trtllm-serve on {server_url} ...")
        wait_http_ready(f"{server_url}/v1/models", args.startup_timeout_s)
        print("[startup] trtllm-serve is ready")

        summary_path = out_dir / "trtllm_baseline_summary.csv"
        with summary_path.open("w", encoding="utf-8", newline="") as sf:
            writer = csv.writer(sf)
            writer.writerow([
                "rate_rps", "total", "ok", "failures", "http_failures",
                "timeout_failures", "request_errors",
                "ttft_p50_us", "ttft_p99_us", "ttft_p999_us",
                "e2e_p50_us", "e2e_p99_us", "e2e_p999_us",
            ])

            if args.warmup_requests > 0:
                print(f"[warmup] {args.warmup_requests} requests at rate={args.warmup_rate}")
                warmup_items = build_work_items(
                    args.warmup_rate, args.warmup_requests,
                    args.prompt_mean, args.prompt_stddev, args.max_new_tokens, 0, factory,
                )
                asyncio.run(execute_workload(server_url, model_name, warmup_items, args.request_timeout_s))
                time.sleep(1.0)

            for idx, rate in enumerate(rates):
                gpu_csv = f"/tmp/gpu_telemetry_trtllm_rate_{rate}.csv"
                remote_start_gpu_monitor(ssh_key, args.ssh_user, args.server_host, gpu_csv)

                items = build_work_items(
                    rate, args.requests_per_rate,
                    args.prompt_mean, args.prompt_stddev, args.max_new_tokens,
                    idx + 1, factory,
                )
                rows = asyncio.run(execute_workload(server_url, model_name, items, args.request_timeout_s))
                time.sleep(1.0)

                remote_stop_gpu_monitor(ssh_key, args.ssh_user, args.server_host)
                try:
                    scp_from(ssh_key, args.ssh_user, args.server_host, gpu_csv,
                             out_dir / f"gpu_telemetry_rate_{rate}.csv")
                except Exception:
                    pass

                raw_csv = out_dir / f"raw_rate_{rate}.csv"
                with raw_csv.open("w", encoding="utf-8", newline="") as rf:
                    w = csv.DictWriter(rf, fieldnames=["request_id", "status", "prompt_tokens",
                                                        "output_tokens", "ttft_us", "e2e_us"])
                    w.writeheader()
                    for r in rows:
                        w.writerow(r)

                s = summarize(rows)
                writer.writerow([
                    rate, s["total"], s["ok"], s["failures"], s["http_failures"],
                    s["timeout_failures"], s["request_errors"],
                    s["ttft_p50_us"], s["ttft_p99_us"], s["ttft_p999_us"],
                    s["e2e_p50_us"], s["e2e_p99_us"], s["e2e_p999_us"],
                ])
                sf.flush()
                print(
                    f"[done] rate={rate} ok={s['ok']} fail={s['failures']} "
                    f"ttft_p99={s['ttft_p99_us']}us e2e_p99={s['e2e_p99_us']}us"
                )

        try:
            scp_from(ssh_key, args.ssh_user, args.server_host, remote_log,
                     out_dir / "trtllm_serve.log")
        except Exception:
            pass

        print(f"[ok] summary: {summary_path}")
        return 0
    finally:
        remote_kill_trtllm(ssh_key, args.ssh_user, args.server_host)


if __name__ == "__main__":
    sys.exit(main())
