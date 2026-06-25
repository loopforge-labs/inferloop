#!/usr/bin/env python3
"""
Toxicity Test: demonstrates PLL routing superiority over Round-Robin
under bursty, heterogeneous-sized LLM workloads.

Timeline:
  Phase 1 (Warmup)     0-10s : 10 RPS, max_tokens=64, uniform short requests
  Phase 2 (The Strike) ~10s  : 8 giant requests (max_tokens=2048), rapid-fire
  Phase 3 (Recovery)   ~25s  : 10 RPS, max_tokens=64, observe rebalancing

Two runs:
  A) InferLoop PLL routing   (disable_credit=0)
  B) Round-Robin baseline    (disable_credit=1)

Collects per-server GPU telemetry at 1s intervals for the chart:
  time, server0_kv_pct, server1_kv_pct, server0_gpu_util, server1_gpu_util
"""

from __future__ import annotations

import argparse
import csv
import os
import shlex
import subprocess
import sys
import time
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent

sys.path.insert(0, str(SCRIPT_DIR))
from run_aliyun_inferloop_sweep import (
    ssh_run,
    ssh_base,
    remote_kill_processes,
    remote_kill_conflicting_gpu_processes,
    remote_patch_yaml,
    remote_start_process,
    remote_run_openai_client,
    remote_wait_for_listen,
    remote_wait_for_connection,
    remote_wait_for_results,
    scp_from,
    remote_start_gpu_monitor,
    remote_stop_gpu_monitor,
    copy_remote_service_logs,
)


def start_services(
    ssh_key: Path,
    user: str,
    server_hosts: list[str],
    server_private_ips: list[str],
    agent_host: str,
    work_root: str,
    model_path: str,
    disable_credit: int,
    cliff_guard: int = 1,
) -> None:
    server_list_value = ";".join(f"{ip}:6001" for ip in server_private_ips)

    server_yaml = [
        {"section": "inferloop", "key": "model_path", "value": model_path},
        {"section": "inferloop", "key": "cliff_guard_enable", "value": cliff_guard},
        {"section": "inferloop", "key": "cliff_high_watermark_pct", "value": 90},
        {"section": "inferloop", "key": "cliff_low_watermark_pct", "value": 75},
        {"section": "inferloop", "key": "cliff_completion_threshold_pct", "value": 60},
        {"section": "inferloop", "key": "cliff_cooldown_steps", "value": 2},
    ]
    for sh in server_hosts:
        remote_patch_yaml(ssh_key, user, sh, f"{work_root}/conf/ifl_server.yaml", server_yaml)

    remote_patch_yaml(ssh_key, user, agent_host, f"{work_root}/conf/ifl_agent.yaml", [
        {"section": "inferloop_agent_downstream", "key": "server_ip", "value": server_private_ips[0]},
        {"section": "inferloop_agent_downstream", "key": "server_port", "value": 6001},
        {"section": "inferloop_agent_downstream", "key": "server_list", "value": server_list_value},
        {"section": "inferloop_agent_server", "key": "listen_ip", "value": "0.0.0.0"},
        {"section": "inferloop_agent_server", "key": "listen_port", "value": 5999},
        {"section": "inferloop_agent_credit", "key": "disable_credit", "value": disable_credit},
        {"section": "inferloop_agent_credit", "key": "max_queue_wait_sec", "value": 31536000},
        {"section": "inferloop_agent_credit", "key": "req_cache_capacity", "value": 256},
        {"section": "inferloop_agent_credit", "key": "req_cache_resume_threshold", "value": 160},
        {"section": "inferloop_agent_credit", "key": "itl_min_threshold_us", "value": 0},
        {"section": "inferloop_agent_credit", "key": "itl_max_threshold_us", "value": 0},
        {"section": "inferloop_openai_gateway", "key": "listen_ip", "value": "0.0.0.0"},
        {"section": "inferloop_openai_gateway", "key": "listen_port", "value": 8080},
        {"section": "inferloop_openai_gateway", "key": "enable_https", "value": 0},
        {"section": "inferloop_openai_gateway", "key": "model_name", "value": "inferloop-default"},
    ])

    for sh in server_hosts:
        remote_kill_conflicting_gpu_processes(ssh_key, user, sh)
    remote_kill_processes(ssh_key, user, agent_host, "inferloop_agent")

    for idx, sh in enumerate(server_hosts):
        remote_start_process(ssh_key, user, sh, work_root, "inferloop_server",
                             f"{work_root}/toxicity_server{idx}.log")
        remote_wait_for_listen(ssh_key, user, sh, 6001, 120)
        print(f"  Server {idx} ({sh}) listening on :6001")

    remote_start_process(ssh_key, user, agent_host, work_root, "inferloop_agent",
                         f"{work_root}/toxicity_agent.log")
    remote_wait_for_listen(ssh_key, user, agent_host, 5999, 30)
    for sip in server_private_ips:
        remote_wait_for_connection(ssh_key, user, agent_host, f"{sip}:6001", 30)
    print("  Agent connected to all servers")


def run_client_phase(
    ssh_key: Path,
    user: str,
    agent_host: str,
    work_root: str,
    total_requests: int,
    tick_ms: int,
    max_new_tokens: int,
    prompt_mean: int,
    prompt_stddev: int,
    phase_label: str,
    client_timeout_s: int = 600,
) -> None:
    ssh_run(ssh_key, user, agent_host,
            f"rm -f {shlex.quote(work_root)}/results.csv", capture=True, check=True)
    print(f"  [{phase_label}] Injecting {total_requests} reqs, tick={tick_ms}ms, max_tokens={max_new_tokens}")
    remote_run_openai_client(
        ssh_key, user, agent_host, work_root,
        total_requests=total_requests,
        tick_ms=tick_ms,
        max_new_tokens=max_new_tokens,
        prompt_mean=prompt_mean,
        prompt_stddev=prompt_stddev,
        csv_output=f"{work_root}/results.csv",
        remote_log_path=f"{work_root}/toxicity_client_{phase_label}.log",
        timeout_s=client_timeout_s,
    )
    remote_wait_for_results(ssh_key, user, agent_host,
                            f"{work_root}/results.csv", total_requests, client_timeout_s)
    print(f"  [{phase_label}] Complete")


def stop_services(ssh_key: Path, user: str, server_hosts: list[str], agent_host: str) -> None:
    remote_kill_processes(ssh_key, user, agent_host, "inferloop_agent")
    for sh in server_hosts:
        remote_kill_conflicting_gpu_processes(ssh_key, user, sh)


def run_one_toxicity(
    ssh_key: Path,
    user: str,
    server_hosts: list[str],
    server_private_ips: list[str],
    agent_host: str,
    work_root: str,
    model_path: str,
    out_dir: Path,
    routing_label: str,
    disable_credit: int,
) -> None:
    """Run the full toxicity test with one routing strategy."""
    label = routing_label
    run_dir = out_dir / label
    run_dir.mkdir(parents=True, exist_ok=True)

    print(f"\n{'='*60}")
    print(f"  TOXICITY TEST: {label.upper()}")
    print(f"{'='*60}")

    print("\n[1] Starting services...")
    start_services(ssh_key, user, server_hosts, server_private_ips,
                   agent_host, work_root, model_path, disable_credit)

    gpu_csv_prefix = f"{work_root}/toxicity_gpu_telemetry"
    for idx, sh in enumerate(server_hosts):
        remote_start_gpu_monitor(ssh_key, user, sh,
                                 f"{gpu_csv_prefix}_server{idx}.csv", interval=1)
    time.sleep(2)

    phase_csvs: dict[str, Path] = {}

    print("\n[2] Phase 1: Warmup (10 RPS, max_tokens=64, 100 requests ≈ 10s)")
    run_client_phase(ssh_key, user, agent_host, work_root,
                     total_requests=100, tick_ms=100, max_new_tokens=64,
                     prompt_mean=64, prompt_stddev=32, phase_label="warmup")
    scp_from(ssh_key, user, agent_host, f"{work_root}/results.csv",
             run_dir / "results_phase1_warmup.csv")
    phase_csvs["warmup"] = run_dir / "results_phase1_warmup.csv"
    time.sleep(1)

    print("\n[3] Phase 2: THE STRIKE (8 giant requests, max_tokens=2048, burst)")
    run_client_phase(ssh_key, user, agent_host, work_root,
                     total_requests=8, tick_ms=50, max_new_tokens=2048,
                     prompt_mean=256, prompt_stddev=64, phase_label="strike")
    scp_from(ssh_key, user, agent_host, f"{work_root}/results.csv",
             run_dir / "results_phase2_strike.csv")
    phase_csvs["strike"] = run_dir / "results_phase2_strike.csv"

    print("\n[4] Phase 3: Recovery (10 RPS, max_tokens=64, 200 requests ≈ 20s)")
    run_client_phase(ssh_key, user, agent_host, work_root,
                     total_requests=200, tick_ms=100, max_new_tokens=64,
                     prompt_mean=64, prompt_stddev=32, phase_label="recovery")
    scp_from(ssh_key, user, agent_host, f"{work_root}/results.csv",
             run_dir / "results_phase3_recovery.csv")
    phase_csvs["recovery"] = run_dir / "results_phase3_recovery.csv"

    time.sleep(2)
    for idx, sh in enumerate(server_hosts):
        remote_stop_gpu_monitor(ssh_key, user, sh, f"{gpu_csv_prefix}_server{idx}.csv")
        try:
            scp_from(ssh_key, user, sh, f"{gpu_csv_prefix}_server{idx}.csv",
                     run_dir / f"gpu_telemetry_server{idx}.csv")
        except subprocess.CalledProcessError:
            print(f"  [warn] failed to fetch GPU telemetry from server {idx}")

    diag_dir = run_dir / "diag"
    for idx, sh in enumerate(server_hosts):
        copy_remote_service_logs(ssh_key, user, sh, work_root, "server", diag_dir,
                                 f"server{idx}", stdout_path=f"{work_root}/toxicity_server{idx}.log")
    copy_remote_service_logs(ssh_key, user, agent_host, work_root, "agent", diag_dir,
                             "agent", stdout_path=f"{work_root}/toxicity_agent.log")

    stop_services(ssh_key, user, server_hosts, agent_host)

    print(f"\n[done] Results in {run_dir}/")
    for name, path in phase_csvs.items():
        if path.exists():
            lines = len(path.read_text().strip().splitlines()) - 1
            print(f"  {name}: {lines} rows")


def main() -> int:
    parser = argparse.ArgumentParser(description="Toxicity Test: PLL vs Round-Robin under burst workload")
    parser.add_argument("--ssh-key", default=str(Path.home() / ".ssh" / "inferloop_exp_ed25519"))
    parser.add_argument("--ssh-user", default="ubuntu")
    parser.add_argument("--server-host-1", required=True, help="Public IP of GPU server 1")
    parser.add_argument("--server-host-2", required=True, help="Public IP of GPU server 2")
    parser.add_argument("--server-private-ip-1", required=True, help="Private IP of GPU server 1")
    parser.add_argument("--server-private-ip-2", required=True, help="Private IP of GPU server 2")
    parser.add_argument("--agent-host", required=True, help="Public IP of Agent/Client machine")
    parser.add_argument("--work-root", default="/home/ubuntu/inferloop/out-inferloop-run")
    parser.add_argument("--model-path", required=True, help="GGUF model path on GPU servers")
    parser.add_argument("--out-dir", required=True, help="Local output directory")
    parser.add_argument("--skip-pll", action="store_true", help="Skip InferLoop PLL run")
    parser.add_argument("--skip-rr", action="store_true", help="Skip Round-Robin baseline run")
    args = parser.parse_args()

    ssh_key = Path(args.ssh_key).expanduser().resolve()
    out_dir = Path(args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    server_hosts = [args.server_host_1, args.server_host_2]
    server_private_ips = [args.server_private_ip_1, args.server_private_ip_2]

    if not args.skip_pll:
        run_one_toxicity(ssh_key, args.ssh_user, server_hosts, server_private_ips,
                         args.agent_host, args.work_root, args.model_path,
                         out_dir, routing_label="inferloop_pll",
                         disable_credit=0)

    if not args.skip_rr:
        run_one_toxicity(ssh_key, args.ssh_user, server_hosts, server_private_ips,
                         args.agent_host, args.work_root, args.model_path,
                         out_dir, routing_label="round_robin",
                         disable_credit=1)

    print(f"\n{'='*60}")
    print(f"  ALL TOXICITY TESTS COMPLETE")
    print(f"  Results: {out_dir}")
    print(f"{'='*60}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
