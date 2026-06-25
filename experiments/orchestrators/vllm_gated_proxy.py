#!/usr/bin/env python3
"""
vLLM Admission-Control Proxy — metrics-based gating for fair comparison.

Sits between the load generator and vLLM's OpenAI-compatible API.
Periodically scrapes vLLM /metrics to obtain KV cache utilization and
queue depth, rejecting new requests when thresholds are exceeded.

This represents a typical production deployment pattern: operators set
static guardrails to prevent OOM and excessive preemption.

Usage:
    python3 vllm_gated_proxy.py \
        --backend-url http://127.0.0.1:8000 \
        --listen-port 8100 \
        --kv-threshold 0.85 \
        --max-waiting 32
"""
from __future__ import annotations

import argparse
import asyncio
import csv
import json
import signal
import sys
import time
from pathlib import Path
from typing import Optional

import aiohttp
from aiohttp import web


class MetricsCache:
    """Periodically scrapes vLLM /metrics and caches the results."""

    def __init__(self, backend_url: str, interval: float = 0.5):
        self.backend_url = backend_url.rstrip("/")
        self.interval = interval
        self.kv_cache_usage: float = 0.0
        self.num_requests_running: int = 0
        self.num_requests_waiting: int = 0
        self.num_preemptions_total: int = 0
        self.last_update: float = 0.0
        self._task: Optional[asyncio.Task] = None

    async def start(self):
        self._task = asyncio.create_task(self._poll_loop())

    async def stop(self):
        if self._task:
            self._task.cancel()
            try:
                await self._task
            except asyncio.CancelledError:
                pass

    async def _poll_loop(self):
        async with aiohttp.ClientSession() as session:
            while True:
                try:
                    async with session.get(
                        f"{self.backend_url}/metrics",
                        timeout=aiohttp.ClientTimeout(total=2),
                    ) as resp:
                        if resp.status == 200:
                            text = await resp.text()
                            self._parse(text)
                            self.last_update = time.monotonic()
                except (aiohttp.ClientError, asyncio.TimeoutError):
                    pass
                await asyncio.sleep(self.interval)

    def _parse(self, text: str):
        for line in text.splitlines():
            if line.startswith("#"):
                continue
            if "kv_cache_usage_perc" in line:
                self._extract("kv_cache_usage_perc", line, "kv_cache_usage")
            elif "num_requests_running" in line and "num_requests_running_total" not in line:
                self._extract("num_requests_running", line, "num_requests_running")
            elif "num_requests_waiting" in line and "num_requests_waiting_total" not in line:
                self._extract("num_requests_waiting", line, "num_requests_waiting")
            elif "num_preemptions_total" in line:
                self._extract("num_preemptions_total", line, "num_preemptions_total")

    def _extract(self, _needle: str, line: str, attr: str):
        parts = line.split()
        if len(parts) >= 2:
            try:
                val = float(parts[-1])
                if attr in ("num_requests_running", "num_requests_waiting", "num_preemptions_total"):
                    setattr(self, attr, int(val))
                else:
                    setattr(self, attr, val)
            except ValueError:
                pass


class GatedProxy:
    def __init__(
        self,
        backend_url: str,
        listen_host: str,
        listen_port: int,
        kv_threshold: float,
        max_waiting: int,
        request_timeout_s: float = 600.0,
        log_path: Optional[Path] = None,
    ):
        self.backend_url = backend_url.rstrip("/")
        self.listen_host = listen_host
        self.listen_port = listen_port
        self.kv_threshold = kv_threshold
        self.max_waiting = max_waiting
        self.request_timeout_s = request_timeout_s
        self.log_path = log_path

        self.metrics = MetricsCache(backend_url, interval=0.5)
        self.total_forwarded = 0
        self.total_rejected = 0
        self.total_timedout = 0
        self._log_file = None
        self._log_writer = None

    async def start(self):
        await self.metrics.start()
        if self.log_path:
            self.log_path.parent.mkdir(parents=True, exist_ok=True)
            self._log_file = self.log_path.open("w", newline="", encoding="utf-8")
            self._log_writer = csv.writer(self._log_file)
            self._log_writer.writerow([
                "timestamp", "action", "kv_usage", "waiting", "running", "preemptions",
            ])

        app = web.Application()
        app.router.add_route("*", "/{path_info:.*}", self._handle)
        runner = web.AppRunner(app)
        await runner.setup()
        site = web.TCPSite(runner, self.listen_host, self.listen_port)
        await site.start()
        print(f"[gated-proxy] listening on {self.listen_host}:{self.listen_port} "
              f"-> {self.backend_url} (kv_thresh={self.kv_threshold}, max_wait={self.max_waiting}, "
              f"req_timeout={self.request_timeout_s}s)",
              file=sys.stderr)

    def _should_reject(self) -> bool:
        if self.metrics.kv_cache_usage > self.kv_threshold:
            return True
        if self.metrics.num_requests_waiting > self.max_waiting:
            return True
        return False

    def _log_decision(self, action: str):
        if self._log_writer:
            self._log_writer.writerow([
                f"{time.time():.6f}",
                action,
                f"{self.metrics.kv_cache_usage:.4f}",
                self.metrics.num_requests_waiting,
                self.metrics.num_requests_running,
                self.metrics.num_preemptions_total,
            ])
            self._log_file.flush()

    async def _handle(self, request: web.Request) -> web.StreamResponse:
        path = request.path
        is_completion = "/v1/chat/completions" in path

        if is_completion and self._should_reject():
            self.total_rejected += 1
            self._log_decision("reject")
            return web.json_response(
                {
                    "error": {
                        "message": "Server overloaded: KV cache or queue threshold exceeded",
                        "type": "server_error",
                        "code": "overloaded",
                    }
                },
                status=503,
                headers={"Retry-After": "1"},
            )

        if is_completion:
            self.total_forwarded += 1
            self._log_decision("forward")

        target_url = f"{self.backend_url}{path}"
        body = await request.read()
        headers = {k: v for k, v in request.headers.items()
                   if k.lower() not in ("host", "content-length", "transfer-encoding")}

        is_stream = False
        if is_completion and body:
            try:
                payload = json.loads(body)
                is_stream = payload.get("stream", False)
            except (json.JSONDecodeError, UnicodeDecodeError):
                pass

        async with aiohttp.ClientSession() as session:
            try:
                async with session.request(
                    request.method,
                    target_url,
                    headers=headers,
                    data=body,
                    timeout=aiohttp.ClientTimeout(total=self.request_timeout_s),
                ) as upstream_resp:
                    if is_stream:
                        resp = web.StreamResponse(
                            status=upstream_resp.status,
                            headers={
                                k: v for k, v in upstream_resp.headers.items()
                                if k.lower() in ("content-type",)
                            },
                        )
                        await resp.prepare(request)
                        async for chunk in upstream_resp.content.iter_any():
                            await resp.write(chunk)
                        await resp.write_eof()
                        return resp
                    else:
                        resp_body = await upstream_resp.read()
                        return web.Response(
                            status=upstream_resp.status,
                            body=resp_body,
                            content_type=upstream_resp.content_type,
                        )
            except asyncio.TimeoutError:
                self.total_timedout += 1
                if is_completion:
                    self._log_decision("timeout")
                return web.json_response(
                    {"error": {"message": f"Request timed out after {self.request_timeout_s}s",
                               "type": "timeout", "code": "timeout"}},
                    status=504,
                )
            except aiohttp.ClientError as exc:
                return web.json_response(
                    {"error": {"message": f"Backend error: {exc}", "type": "proxy_error"}},
                    status=502,
                )

    async def stop(self):
        await self.metrics.stop()
        if self._log_file:
            self._log_file.close()


async def run_proxy(args):
    proxy = GatedProxy(
        backend_url=args.backend_url,
        listen_host=args.listen_host,
        listen_port=args.listen_port,
        kv_threshold=args.kv_threshold,
        max_waiting=args.max_waiting,
        request_timeout_s=args.request_timeout_s,
        log_path=Path(args.log) if args.log else None,
    )
    await proxy.start()

    stop_event = asyncio.Event()
    loop = asyncio.get_running_loop()
    for sig in (signal.SIGTERM, signal.SIGINT):
        loop.add_signal_handler(sig, stop_event.set)

    await stop_event.wait()
    await proxy.stop()
    print(f"[gated-proxy] shutdown: forwarded={proxy.total_forwarded} "
          f"rejected={proxy.total_rejected} timedout={proxy.total_timedout}",
          file=sys.stderr)


def main():
    parser = argparse.ArgumentParser(description="vLLM admission-control proxy")
    parser.add_argument("--backend-url", default="http://127.0.0.1:8000",
                        help="vLLM backend URL")
    parser.add_argument("--listen-host", default="0.0.0.0")
    parser.add_argument("--listen-port", type=int, default=8100,
                        help="Proxy listen port")
    parser.add_argument("--kv-threshold", type=float, default=0.85,
                        help="Reject when KV cache utilization exceeds this (0-1)")
    parser.add_argument("--max-waiting", type=int, default=32,
                        help="Reject when num_requests_waiting exceeds this")
    parser.add_argument("--request-timeout-s", type=float, default=600.0,
                        help="Per-request timeout in seconds (set to match InferLoop for fair comparison)")
    parser.add_argument("--log", default="",
                        help="Path to write admission decision CSV log")
    args = parser.parse_args()
    asyncio.run(run_proxy(args))


if __name__ == "__main__":
    main()
