#!/usr/bin/env python3
"""
Remote InferLoop sweep runner for the single-VM paper workflow, with
optional multi-server routing when a second GPU host is provided.

This runner executes from the local workstation and orchestrates:
- patching remote runtime YAML under WORK_ROOT/conf
- restarting remote InferLoop server and agent
- running the client on the agent host for each rate
- collecting raw CSVs and a local summary CSV
"""

from __future__ import annotations

import argparse
import atexit
import csv
import json
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import Dict, List, Sequence


SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parents[2]



def default_ssh_key() -> Path:
    candidates = [
        REPO_ROOT / "tmp" / "ssh" / "inferloop_exp_ed25519",
        REPO_ROOT / "tmp" / "ssh" / "aliyun_inferloop_ed25519",
    ]
    for candidate in candidates:
        if candidate.exists():
            return candidate
    return candidates[0]


DEFAULT_SSH_KEY = default_ssh_key()

_SSH_CTL_DIR: str | None = None


def _ssh_ctl_dir() -> str:
    global _SSH_CTL_DIR
    if _SSH_CTL_DIR is None:
        _SSH_CTL_DIR = "/tmp/il_ssh"
        os.makedirs(_SSH_CTL_DIR, exist_ok=True)
    return _SSH_CTL_DIR


def _ssh_mux_opts() -> List[str]:
    return []


def run_local(cmd: Sequence[str], *, capture: bool = True, check: bool = True) -> subprocess.CompletedProcess:
    cp = subprocess.run(list(cmd), check=False, text=True, capture_output=capture)
    if cp.returncode != 0:
        print(f"[run_local] exit={cp.returncode} cmd={cmd[:6]}...", file=sys.stderr)
        if cp.stdout:
            print(f"[run_local] stdout (last 500): ...{cp.stdout[-500:]}", file=sys.stderr)
        if cp.stderr:
            print(f"[run_local] stderr (last 500): ...{cp.stderr[-500:]}", file=sys.stderr)
        if check:
            raise subprocess.CalledProcessError(cp.returncode, cmd, cp.stdout, cp.stderr)
    return cp


_PROXY_JUMP_MAP: Dict[str, str] = {}


def register_proxy_jump(host: str, proxy_host: str, real_host: str) -> None:
    _PROXY_JUMP_MAP[host] = f"-o ProxyJump={proxy_host} -o HostName={real_host}"


def ssh_base(ssh_key: Path, user: str, host: str) -> List[str]:
    base = [
        "ssh",
        "-i", str(ssh_key),
        "-o", "StrictHostKeyChecking=no",
        "-o", "ServerAliveInterval=15",
        "-o", "ServerAliveCountMax=4",
        "-o", "ConnectTimeout=15",
        "-o", "TCPKeepAlive=yes",
    ]
    pj = _PROXY_JUMP_MAP.get(host)
    if pj:
        for tok in pj.split():
            base.append(tok)
    base.extend(_ssh_mux_opts())
    base.append(f"{user}@{host}")
    return base


def ssh_run(
    ssh_key: Path,
    user: str,
    host: str,
    remote_cmd: str,
    *,
    capture: bool = True,
    check: bool = True,
    retries: int = 5,
    retry_delay: float = 3.0,
) -> subprocess.CompletedProcess:
    for attempt in range(retries):
        cp = run_local([*ssh_base(ssh_key, user, host), remote_cmd], capture=capture, check=False)
        if cp.returncode == 0:
            return cp
        if cp.returncode == 255 and attempt < retries - 1:
            print(f"[ssh_run] SSH exit 255 to {host}, retry {attempt+1}/{retries} in {retry_delay}s", file=sys.stderr)
            if cp.stderr:
                print(f"[ssh_run] stderr: ...{cp.stderr[-300:]}", file=sys.stderr)
            time.sleep(retry_delay)
            retry_delay = min(retry_delay * 2, 30.0)
            continue
        if check:
            raise subprocess.CalledProcessError(cp.returncode, cp.args, cp.stdout, cp.stderr)
        return cp
    return cp


def scp_from(ssh_key: Path, user: str, host: str, remote_path: str, local_path: Path) -> None:
    local_path.parent.mkdir(parents=True, exist_ok=True)
    extra: List[str] = []
    pj = _PROXY_JUMP_MAP.get(host)
    if pj:
        for tok in pj.split():
            extra.append(tok)
    run_local(
        [
            "scp",
            "-i", str(ssh_key),
            "-o", "StrictHostKeyChecking=no",
            *extra,
            *_ssh_mux_opts(),
            f"{user}@{host}:{remote_path}",
            str(local_path),
        ],
        capture=True,
        check=True,
    )


def scp_to(ssh_key: Path, user: str, host: str, local_path: Path, remote_path: str) -> None:
    extra: List[str] = []
    pj = _PROXY_JUMP_MAP.get(host)
    if pj:
        for tok in pj.split():
            extra.append(tok)
    run_local(
        [
            "scp",
            "-i", str(ssh_key),
            "-o", "StrictHostKeyChecking=no",
            *extra,
            *_ssh_mux_opts(),
            str(local_path),
            f"{user}@{host}:{remote_path}",
        ],
        capture=True,
        check=True,
    )


def remote_latest_matching_file(ssh_key: Path, user: str, host: str, pattern: str) -> str:
    remote_cmd = f"""python3 - <<'PY'
from pathlib import Path

matches = sorted(Path("/").glob({pattern.lstrip('/')!r}), key=lambda p: p.stat().st_mtime)
print(matches[-1] if matches else "")
PY"""
    cp = ssh_run(ssh_key, user, host, remote_cmd, capture=True, check=True)
    return cp.stdout.strip()


def yaml_set(text: str, section: str, key: str, value) -> str:
    lines = text.split("\n")
    out: List[str] = []
    in_section = False

    for line in lines:
        stripped = line.lstrip()

        if stripped.startswith(section + ":"):
            in_section = True
            out.append(line)
            continue

        if in_section and stripped and not stripped.startswith("#") and not stripped.startswith("-"):
            indent = len(line) - len(stripped)
            if indent == 0:
                in_section = False

        if in_section:
            prefix = "  " + key + ":"
            if stripped.startswith(key + ":"):
                if isinstance(value, str):
                    line = f'  {key}: "{value}"'
                else:
                    line = f"  {key}: {value}"

        out.append(line)

    return "\n".join(out)


def remote_patch_yaml(
    ssh_key: Path,
    user: str,
    host: str,
    yaml_path: str,
    updates: List[Dict[str, object]],
) -> None:
    payload = json.dumps(updates)
    remote_cmd = f"""python3 - <<'PY'
from pathlib import Path
import json

path = Path({yaml_path!r})
updates = json.loads({payload!r})
text = path.read_text()

def yaml_set(text, section, key, value):
    lines = text.split("\\n")
    out = []
    in_section = False
    for line in lines:
        stripped = line.lstrip()
        if stripped.startswith(section + ":"):
            in_section = True
            out.append(line)
            continue
        if in_section and stripped and not stripped.startswith("#") and not stripped.startswith("-"):
            indent = len(line) - len(stripped)
            if indent == 0:
                in_section = False
        if in_section and stripped.startswith(key + ":"):
            if isinstance(value, str):
                line = f'  {{key}}: "{{value}}"'
            else:
                line = f"  {{key}}: {{value}}"
        out.append(line)
    return "\\n".join(out)

for item in updates:
    text = yaml_set(text, item["section"], item["key"], item["value"])

path.write_text(text + ("\\n" if not text.endswith("\\n") else ""))
print(path.read_text())
PY"""
    ssh_run(ssh_key, user, host, remote_cmd, capture=True, check=True)


def remote_kill_processes(ssh_key: Path, user: str, host: str, exe_name: str) -> None:
    bracket_pat = f"[{exe_name[0]}]{exe_name[1:]}"
    remote_cmd = f"ps -eo pid,args | grep '{bracket_pat}' | awk '{{print $1}}' | xargs -r kill -9 2>/dev/null; echo ok"
    ssh_run(ssh_key, user, host, remote_cmd, capture=True, check=False)


def remote_start_gpu_monitor(
    ssh_key: Path, user: str, host: str, remote_csv_path: str, interval: int = 1,
) -> None:
    csv_q = shlex.quote(remote_csv_path)
    remote_cmd = f"""python3 - <<'PY'
import subprocess, os, pathlib
csv_path = {remote_csv_path!r}
pathlib.Path(csv_path).parent.mkdir(parents=True, exist_ok=True)
subprocess.run(["pkill", "nvidia-smi"], capture_output=True)
with open(csv_path, "w") as f:
    f.write("timestamp,gpu_util_pct,mem_util_pct,mem_used_mib,mem_total_mib,power_w\\n")
p = subprocess.Popen(
    ["nvidia-smi",
     "--query-gpu=timestamp,utilization.gpu,utilization.memory,memory.used,memory.total,power.draw",
     "--format=csv,noheader,nounits",
     "-l", "{interval}"],
    stdout=open(csv_path, "a"),
    stderr=subprocess.DEVNULL,
    stdin=subprocess.DEVNULL,
    start_new_session=True,
)
print(p.pid)
PY"""
    cp = ssh_run(ssh_key, user, host, remote_cmd, capture=True, check=False)
    pid = cp.stdout.strip().splitlines()[-1] if cp.stdout.strip() else "?"
    print(f"[gpu-monitor] started on {host}, pid={pid}, csv={remote_csv_path}")


def remote_stop_gpu_monitor(
    ssh_key: Path, user: str, host: str, remote_csv_path: str,
) -> None:
    remote_cmd = f"""python3 - <<'PY'
import subprocess, time
subprocess.run(["pkill", "nvidia-smi"], capture_output=True)
time.sleep(0.5)
import pathlib
p = pathlib.Path({remote_csv_path!r})
lines = len(p.read_text().splitlines()) if p.exists() else 0
print(f"{{lines}} lines in {{p}}")
PY"""
    ssh_run(ssh_key, user, host, remote_cmd, capture=True, check=False)


def remote_kill_conflicting_gpu_processes(ssh_key: Path, user: str, host: str) -> None:
    remote_cmd = (
        "for pat in '[i]nferloop_server' '[v]llm.entrypoints' '[c]ollect_vllm_metrics' '[s]tart_vllm_server'; do"
        "  ps -eo pid,args | grep \"$pat\" | awk '{print $1}' | xargs -r kill -9 2>/dev/null;"
        " done; echo ok"
    )
    ssh_run(ssh_key, user, host, remote_cmd, capture=True, check=False)


def remote_sync_runtime_artifacts(
    ssh_key: Path,
    user: str,
    host: str,
    build_root: str,
    work_root: str,
    binaries: Sequence[str],
    *,
    copy_plugin: bool = False,
) -> None:
    bin_copy_lines = "\n".join(
        [f"cp -f {shlex.quote(build_root)}/bin/{name} {shlex.quote(work_root)}/bin/" for name in binaries]
    )
    plugin_copy_line = (
        f"cp -f {shlex.quote(build_root)}/plugin/libifl_server_service.so {shlex.quote(work_root)}/plugin/"
        if copy_plugin
        else ""
    )
    remote_cmd = f"""bash -lc '
set -euo pipefail
mkdir -p {shlex.quote(work_root)}/bin {shlex.quote(work_root)}/lib {shlex.quote(work_root)}/plugin
if [ "$(readlink -f {shlex.quote(build_root)})" = "$(readlink -f {shlex.quote(work_root)})" ]; then
  exit 0
fi
test -f {shlex.quote(build_root)}/lib/libsdp.so
cp -f {shlex.quote(build_root)}/lib/libsdp.so {shlex.quote(work_root)}/lib/
{bin_copy_lines}
{plugin_copy_line}
'"""
    ssh_run(ssh_key, user, host, remote_cmd, capture=True, check=True)


def render_remote_env_exports(names: Sequence[str]) -> str:
    lines: List[str] = []
    for name in names:
        value = os.environ.get(name)
        if value:
            lines.append(f"export {name}={shlex.quote(value)}")
    return "\n".join(lines)


def remote_start_process(
    ssh_key: Path,
    user: str,
    host: str,
    work_root: str,
    exe_name: str,
    remote_log_path: str,
) -> int:
    extra_env_exports = render_remote_env_exports(["INFERLOOP_BATCH_TRACE"])
    remote_cmd = f"""bash -lc '
set -euo pipefail
cd {shlex.quote(work_root)}
export WORK_ROOT={shlex.quote(work_root)}
export WORK_DATA_ROOT={shlex.quote(work_root)}
TRTLLM_LIBS="$HOME/inferloop/.venv-trtllm312/lib/python3.12/site-packages/tensorrt_llm/libs"
TRT_LIBS="$HOME/inferloop/.venv-trtllm312/lib/python3.12/site-packages/tensorrt_libs"
CUDA_LIBS="$HOME/inferloop/.venv-trtllm312/lib/python3.12/site-packages/nvidia/cuda_runtime/lib"
CUBLAS_LIBS="$HOME/inferloop/.venv-trtllm312/lib/python3.12/site-packages/nvidia/cublas/lib"
CUDNN_LIBS="$HOME/inferloop/.venv-trtllm312/lib/python3.12/site-packages/nvidia/cudnn/lib"
CU13_LIBS="$HOME/inferloop/.venv-trtllm312/lib/python3.12/site-packages/nvidia/cu13/lib"
export INFERLOOP_TRTLLM_LIB_DIR="$TRTLLM_LIBS"
export LD_LIBRARY_PATH={shlex.quote(work_root)}/lib:{shlex.quote(work_root)}/plugin:$TRTLLM_LIBS:$TRT_LIBS:$CUDA_LIBS:$CUBLAS_LIBS:$CUDNN_LIBS:$CU13_LIBS:${{LD_LIBRARY_PATH:-}}
{extra_env_exports}
mkdir -p "$(dirname {shlex.quote(remote_log_path)})"
nohup ./bin/{exe_name} -t 1 -n 1 > {shlex.quote(remote_log_path)} 2>&1 < /dev/null &
echo $!
'"""
    cp = ssh_run(ssh_key, user, host, remote_cmd, capture=True, check=True)
    return int(cp.stdout.strip().splitlines()[-1])


def remote_run_openai_client(
    ssh_key: Path,
    user: str,
    host: str,
    work_root: str,
    *,
    total_requests: int,
    tick_ms: int,
    max_new_tokens: int,
    prompt_mean: int,
    prompt_stddev: int,
    csv_output: str,
    remote_log_path: str,
    timeout_s: int,
    gateway_port: int = 8080,
    model: str = "inferloop-default",
) -> None:
    local_runner = SCRIPT_DIR.parent / "helpers" / "openai_chat_bench.py"
    remote_runner = f"{work_root}/bin/openai_chat_bench.py"
    ssh_run(ssh_key, user, host, f"mkdir -p {shlex.quote(work_root)}/bin", capture=True, check=True)
    scp_to(ssh_key, user, host, local_runner, remote_runner)
    remote_cmd = f"""bash -lc '
set -euo pipefail
cd {shlex.quote(work_root)}
mkdir -p "$(dirname {shlex.quote(remote_log_path)})" "$(dirname {shlex.quote(csv_output)})"
python3 {shlex.quote(remote_runner)} \
  --base-url {shlex.quote(f"http://127.0.0.1:{gateway_port}/v1")} \
  --model {shlex.quote(model)} \
  --requests {int(total_requests)} \
  --concurrency {max(1, int(total_requests))} \
  --tick-ms {int(tick_ms)} \
  --prompt-tokens {int(prompt_mean)} \
  --prompt-stddev {int(prompt_stddev)} \
  --max-tokens {int(max_new_tokens)} \
  --csv-output {shlex.quote(csv_output)} \
  --timeout-sec {int(timeout_s)} > {shlex.quote(remote_log_path)} 2>&1
'"""
    ssh_run(ssh_key, user, host, remote_cmd, capture=True, check=True, retries=1)


def remote_wait_for_listen(
    ssh_key: Path,
    user: str,
    host: str,
    port: int,
    timeout_s: float,
) -> None:
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        cp = ssh_run(
            ssh_key,
            user,
            host,
            f"ss -ltn 2>/dev/null | grep -q ':{port}' && echo True || echo False",
            capture=True,
            check=True,
        )
        if cp.stdout.strip().endswith("True"):
            return
        time.sleep(1.0)
    raise RuntimeError(f"{host} did not listen on {port} within {timeout_s:.1f}s")


def remote_wait_for_connection(
    ssh_key: Path,
    user: str,
    host: str,
    needle: str,
    timeout_s: float,
) -> None:
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        cp = ssh_run(
            ssh_key,
            user,
            host,
            f"ss -tn 2>/dev/null | grep -q {shlex.quote(needle)} && echo True || echo False",
            capture=True,
            check=True,
        )
        if cp.stdout.strip().endswith("True"):
            return
        time.sleep(1.0)
    raise RuntimeError(f"{host} did not establish connection containing {needle!r}")


def nearest_rank_percentile(values: List[int], pct: float) -> int:
    if not values:
        return 0
    vals = sorted(values)
    idx = max(0, int((pct / 100.0) * len(vals) + 0.999999) - 1)
    if idx >= len(vals):
        idx = len(vals) - 1
    return vals[idx]


def load_csv_rows(path: Path) -> List[Dict[str, str]]:
    with path.open("r", encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def summarize_results(rows: List[Dict[str, str]]) -> Dict[str, object]:
    total = len(rows)

    def status_code(row: Dict[str, str]) -> int:
        if "status_code" in row:
            return int(row.get("status_code", "0"))
        return int(row.get("status", "0"))

    ok_rows = [r for r in rows if status_code(r) == 200]
    non_ok = total - len(ok_rows)
    preempted = sum(1 for r in rows if status_code(r) in (-5, -1))
    kv_overflow_reject = sum(1 for r in rows if status_code(r) == -2)
    decode_fail = sum(1 for r in rows if status_code(r) == -3)
    send_fail = sum(1 for r in rows if status_code(r) == -4)
    queue_timeout = sum(1 for r in rows if status_code(r) == -6)
    queue_full = sum(1 for r in rows if status_code(r) == -7)
    deadline_exceeded = sum(1 for r in rows if status_code(r) == -8)
    other_fail = (
        non_ok
        - preempted
        - kv_overflow_reject
        - decode_fail
        - send_fail
        - queue_timeout
        - queue_full
        - deadline_exceeded
    )
    ttfts = [int(r.get("ttft_us", "0")) for r in ok_rows if int(r.get("ttft_us", "0")) > 0]
    e2es = [int(r.get("e2e_us", "0")) for r in ok_rows if int(r.get("e2e_us", "0")) > 0]
    # Client submit and server admit timestamps are in different steady-clock
    # domains in the cross-machine deployment, so admission_wait_us is not a
    # valid metric here. Keep the columns for CSV compatibility, but leave
    # them blank instead of pretending the value is zero.

    return {
        "total": total,
        "ok": len(ok_rows),
        "non_ok": non_ok,
        "preempted": preempted,
        "kv_overflow_reject": kv_overflow_reject,
        "decode_fail": decode_fail,
        "send_fail": send_fail,
        "queue_timeout": queue_timeout,
        "queue_full": queue_full,
        "deadline_exceeded": deadline_exceeded,
        "other_fail": other_fail,
        "admit_wait_p50_us": "",
        "admit_wait_p99_us": "",
        "ttft_p50_us": nearest_rank_percentile(ttfts, 50.0),
        "ttft_p99_us": nearest_rank_percentile(ttfts, 99.0),
        "ttft_p999_us": nearest_rank_percentile(ttfts, 99.9),
        "e2e_p50_us": nearest_rank_percentile(e2es, 50.0),
        "e2e_p99_us": nearest_rank_percentile(e2es, 99.0),
        "e2e_p999_us": nearest_rank_percentile(e2es, 99.9),
    }


def parse_rates(raw: str) -> List[int]:
    vals = [int(tok.strip()) for tok in raw.split(",") if tok.strip()]
    if not vals:
        raise ValueError("empty rates list")
    return vals


def remote_wait_for_results(
    ssh_key: Path,
    user: str,
    host: str,
    results_path: str,
    expected_rows: int,
    timeout_s: int,
) -> None:
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        cp = ssh_run(
            ssh_key,
            user,
            host,
            f"""python3 - <<'PY'
from pathlib import Path
path = Path({results_path!r})
if not path.exists():
    print("MISSING")
else:
    with path.open("r", encoding="utf-8", errors="ignore") as f:
        count = sum(1 for _ in f)
    print(count)
PY""",
            capture=True,
            check=True,
        )
        text = cp.stdout.strip()
        if text != "MISSING":
            try:
                if int(text) > expected_rows:
                    return
            except ValueError:
                pass
        time.sleep(1.0)
    raise RuntimeError(f"results file {results_path} not ready within {timeout_s}s")


def copy_remote_service_logs(
    ssh_key: Path,
    user: str,
    host: str,
    work_root: str,
    service_name: str,
    dest_dir: Path,
    prefix: str,
    stdout_path: str | None = None,
) -> None:
    dest_dir.mkdir(parents=True, exist_ok=True)
    if stdout_path is None:
        stdout_path = f"{work_root}/sweep_{service_name}_stdout.log"
    try:
        scp_from(ssh_key, user, host, stdout_path, dest_dir / f"{prefix}_{service_name}_stdout.log")
    except subprocess.CalledProcessError:
        pass

    for kind in ("run_log", "stat_log", "inf_log"):
        latest = remote_latest_matching_file(
            ssh_key,
            user,
            host,
            f"{work_root}/log/inferloop_{service_name}-*/{kind}/*.log",
        )
        if latest:
            try:
                scp_from(ssh_key, user, host, latest, dest_dir / f"{prefix}_{service_name}_{kind}.log")
            except subprocess.CalledProcessError:
                pass


def main() -> int:
    parser = argparse.ArgumentParser(description="Run InferLoop sweep against a cloud VM or optional multi-host deployment.")
    parser.add_argument("--ssh-key", default=str(DEFAULT_SSH_KEY))
    parser.add_argument("--ssh-user", default="ubuntu")
    parser.add_argument("--server-host", required=True, help="Public SSH host for InferLoop GPU server.")
    parser.add_argument("--server-host-2", default="", help="Optional second public SSH host for InferLoop GPU server.")
    parser.add_argument("--agent-host", default="", help="Public SSH host for agent/client machine (defaults to server-host).")
    parser.add_argument("--server-private-ip", default="127.0.0.1", help="IP that the agent uses to reach the GPU server.")
    parser.add_argument("--server-private-ip-2", default="", help="Optional second private IP that the CPU agent uses to reach a second GPU server.")
    parser.add_argument("--server-work-root", default="/home/ubuntu/inferloop/out-inferloop-run")
    parser.add_argument("--agent-work-root", default="/home/ubuntu/inferloop/out-inferloop-run")
    parser.add_argument("--server-build-root", default="/home/ubuntu/inferloop/out/linux-cloud",
                        help="Build output root on GPU server host (source of server/plugin/libsdp binaries).")
    parser.add_argument("--agent-build-root", default="",
                        help="Optional build output root on agent host (source of agent/client/libsdp binaries).")
    parser.add_argument("--force-runtime-sync", type=int, default=1,
                        help="If 1, copy runtime binaries from build root to work root before each sweep.")
    parser.add_argument("--backend", choices=("llama", "trt"), default="llama",
                        help="InferLoop backend to run on the GPU server.")
    parser.add_argument("--model-path", required=True,
                        help="Model path on the server host. For llama: GGUF file. For trt: engine dir.")
    parser.add_argument("--trt-num-layers", type=int, default=0,
                        help="TRT model layer count written into server YAML.")
    parser.add_argument("--trt-num-kv-heads", type=int, default=0,
                        help="TRT KV head count written into server YAML.")
    parser.add_argument("--trt-head-dim", type=int, default=0,
                        help="TRT head dimension written into server YAML.")
    parser.add_argument("--trt-vocab-size", type=int, default=0,
                        help="TRT vocab size written into server YAML.")
    parser.add_argument("--trt-tokens-per-block", type=int, default=64,
                        help="TRT paged-KV tokens per block.")
    parser.add_argument("--trt-kv-elem-bytes", type=int, default=2,
                        help="TRT KV element size in bytes.")
    parser.add_argument("--trt-max-tokens", type=int, default=0,
                        help="Optional TRT max token cap for KV pool sizing.")
    parser.add_argument("--trt-eog-token", type=int, default=-1,
                        help="TRT end-of-generation token id.")
    parser.add_argument("--rates", default="1,2,5,10,15,20,30,40")
    parser.add_argument("--requests-per-rate", type=int, default=200)
    parser.add_argument("--max-new-tokens", type=int, default=128)
    parser.add_argument("--prompt-mean", type=int, default=256)
    parser.add_argument("--prompt-stddev", type=int, default=128)
    parser.add_argument("--tidal-period-ms", type=int, default=0, help="Optional tidal pacing period in milliseconds. 0 = fixed-rate.")
    parser.add_argument("--tidal-low-tick-ms", type=int, default=0, help="Fastest send tick in tidal mode.")
    parser.add_argument("--tidal-high-tick-ms", type=int, default=0, help="Slowest send tick in tidal mode.")
    parser.add_argument("--deadline-budget-ms", type=int, default=0, help="Per-request deadline budget in ms. 0 = no deadline.")
    parser.add_argument("--high-watermark", type=int, default=80, help="Deprecated alias of --req-cache-capacity.")
    parser.add_argument("--low-watermark", type=int, default=50, help="Deprecated alias of --req-cache-resume-threshold.")
    parser.add_argument("--req-cache-capacity", type=int, default=-1, help="Server/Agent waiting-queue capacity (-1 uses high-watermark).")
    parser.add_argument("--req-cache-resume-threshold", type=int, default=-1, help="Resume threshold for Server/Agent waiting queue (-1 uses low-watermark).")
    parser.add_argument("--admit-delay-ms", type=int, default=0)
    parser.add_argument("--disable-backpressure", type=int, default=0)
    parser.add_argument("--disable-credit", type=int, default=0)
    parser.add_argument("--credit-gate-threshold", type=int, default=4096, help="DEPRECATED; ignored.")
    parser.add_argument("--max-queue-wait-sec", type=int, default=30, help="Max time a request may wait in the agent local queue.")
    parser.add_argument("--n-ctx", type=int, default=-1, help="Server n_ctx (KV token pool size). -1 = keep YAML default (auto-detect).")
    parser.add_argument("--max-sequences", type=int, default=-1, help="Server max_sequences (active CUDA slots). -1 = keep YAML default.")
    parser.add_argument("--max-cached-jobs", type=int, default=-1, help="Server max_cached_jobs (staged queue). -1 = keep YAML default.")
    parser.add_argument("--itl-min-threshold-us", type=int, default=0, help="ITL lower threshold (us/token) for adaptive admission gate. 0 = disabled.")
    parser.add_argument("--itl-max-threshold-us", type=int, default=0, help="ITL upper threshold (us/token) for adaptive admission gate. 0 = disabled.")
    parser.add_argument("--itl-p-max", type=int, default=80, help="Max throttle probability (0-100) when ITL is between min and max thresholds.")
    parser.add_argument("--cliff-guard-enable", type=int, default=1, help="Enable GPU-local cliff guard that defers admissions instead of evicting.")
    parser.add_argument("--cliff-high-watermark-pct", type=int, default=90, help="KV utilization watermark that marks cliff pressure.")
    parser.add_argument("--cliff-low-watermark-pct", type=int, default=75, help="Release watermark for cliff guard hysteresis.")
    parser.add_argument("--cliff-completion-threshold-pct", type=int, default=60, help="Average completion threshold that prefers deferral over eviction.")
    parser.add_argument("--cliff-cooldown-steps", type=int, default=2, help="Decode steps to pause eviction-based admissions after a cliff event.")
    parser.add_argument("--overdraft-ratio-pct", type=int, default=25, help="DEPRECATED; ignored by dynamic overdraft admission.")
    parser.add_argument("--kv-overdraft-ratio-pct", type=int, default=-1, help="DEPRECATED server-side overdraft; ignored by new code.")
    parser.add_argument("--initial-credit", type=int, default=-1, help="Deprecated compatibility flag; ignored.")
    parser.add_argument("--warmup-requests", type=int, default=0, help="Number of warmup requests before measured sweep (discarded).")
    parser.add_argument("--warmup-rate", type=int, default=5, help="Arrival rate for warmup requests.")
    parser.add_argument("--startup-timeout-s", type=int, default=120)
    parser.add_argument("--client-timeout-s", type=int, default=900)
    parser.add_argument("--out-dir", required=True)
    parser.add_argument("--proxy-jump", default="", help="SSH ProxyJump spec for agent-host, e.g. 'ubuntu@jumphost'. Also requires --agent-real-host.")
    parser.add_argument("--agent-real-host", default="", help="Real hostname/IP to connect to after ProxyJump (private IP of agent).")
    args = parser.parse_args()
    if not args.agent_host:
        args.agent_host = args.server_host

    if args.proxy_jump and args.agent_real_host:
        register_proxy_jump(args.agent_host, args.proxy_jump, args.agent_real_host)

    ssh_key = Path(args.ssh_key).expanduser().resolve()
    out_dir = Path(args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    rates = parse_rates(args.rates)
    req_cache_capacity = args.req_cache_capacity if args.req_cache_capacity >= 0 else args.high_watermark
    req_cache_resume_threshold = (
        args.req_cache_resume_threshold if args.req_cache_resume_threshold >= 0 else args.low_watermark
    )

    server_hosts = [args.server_host]
    server_private_ips = [args.server_private_ip]
    if args.server_host_2 and args.server_private_ip_2:
        server_hosts.append(args.server_host_2)
        server_private_ips.append(args.server_private_ip_2)
    elif args.server_host_2 or args.server_private_ip_2:
        raise ValueError("server-host-2 and server-private-ip-2 must be provided together")
    server_list_value = ";".join(f"{ip}:6001" for ip in server_private_ips)

    summary_path = out_dir / "inferloop_cloud_sweep_summary.csv"
    with summary_path.open("w", encoding="utf-8", newline="") as sf:
        writer = csv.writer(sf)
        writer.writerow(
            [
                "rate_rps",
                "total",
                "ok",
                "non_ok",
                "preempted",
                "kv_overflow_reject",
                "decode_fail",
                "send_fail",
                "queue_timeout",
                "queue_full",
                "deadline_exceeded",
                "other_fail",
                "admit_wait_p50_us",
                "admit_wait_p99_us",
                "ttft_p50_us",
                "ttft_p99_us",
                "ttft_p999_us",
                "e2e_p50_us",
                "e2e_p99_us",
                "e2e_p999_us",
            ]
        )

        server_yaml_updates = [
            {"section": "inferloop", "key": "backend", "value": args.backend},
            {"section": "inferloop", "key": "model_path", "value": args.model_path},
            {"section": "inferloop", "key": "cliff_guard_enable", "value": args.cliff_guard_enable},
            {"section": "inferloop", "key": "cliff_high_watermark_pct", "value": args.cliff_high_watermark_pct},
            {"section": "inferloop", "key": "cliff_low_watermark_pct", "value": args.cliff_low_watermark_pct},
            {"section": "inferloop", "key": "cliff_completion_threshold_pct", "value": args.cliff_completion_threshold_pct},
            {"section": "inferloop", "key": "cliff_cooldown_steps", "value": args.cliff_cooldown_steps},
        ]
        if args.backend == "trt":
            server_yaml_updates.extend(
                [
                    {"section": "inferloop", "key": "trt_num_layers", "value": args.trt_num_layers},
                    {"section": "inferloop", "key": "trt_num_kv_heads", "value": args.trt_num_kv_heads},
                    {"section": "inferloop", "key": "trt_head_dim", "value": args.trt_head_dim},
                    {"section": "inferloop", "key": "trt_vocab_size", "value": args.trt_vocab_size},
                    {"section": "inferloop", "key": "trt_tokens_per_block", "value": args.trt_tokens_per_block},
                    {"section": "inferloop", "key": "trt_kv_elem_bytes", "value": args.trt_kv_elem_bytes},
                    {"section": "inferloop", "key": "trt_max_tokens", "value": args.trt_max_tokens},
                    {"section": "inferloop", "key": "trt_eog_token", "value": args.trt_eog_token},
                ]
            )
        if args.n_ctx >= 0:
            server_yaml_updates.append({"section": "inferloop", "key": "n_ctx", "value": args.n_ctx})
        if args.max_sequences >= 0:
            server_yaml_updates.append({"section": "inferloop", "key": "max_sequences", "value": args.max_sequences})
        if args.max_cached_jobs >= 0:
            server_yaml_updates.append({"section": "inferloop", "key": "max_cached_jobs", "value": args.max_cached_jobs})

        for server_host in server_hosts:
            remote_patch_yaml(
                ssh_key,
                args.ssh_user,
                server_host,
                f"{args.server_work_root}/conf/ifl_server.yaml",
                server_yaml_updates,
            )
        remote_patch_yaml(
            ssh_key,
            args.ssh_user,
            args.agent_host,
            f"{args.agent_work_root}/conf/ifl_agent.yaml",
            [
                {"section": "inferloop_agent_downstream", "key": "server_ip", "value": args.server_private_ip},
                {"section": "inferloop_agent_downstream", "key": "server_port", "value": 6001},
                {"section": "inferloop_agent_downstream", "key": "server_list", "value": server_list_value},
                {"section": "inferloop_agent_server", "key": "listen_ip", "value": "0.0.0.0"},
                {"section": "inferloop_agent_server", "key": "listen_port", "value": 5999},
                {"section": "inferloop_agent_credit", "key": "disable_credit", "value": args.disable_credit},
                {"section": "inferloop_agent_credit", "key": "max_queue_wait_sec", "value": args.max_queue_wait_sec},
                {"section": "inferloop_agent_credit", "key": "req_cache_capacity", "value": req_cache_capacity},
                {"section": "inferloop_agent_credit", "key": "req_cache_resume_threshold", "value": req_cache_resume_threshold},
                {"section": "inferloop_agent_credit", "key": "itl_min_threshold_us", "value": args.itl_min_threshold_us},
                {"section": "inferloop_agent_credit", "key": "itl_max_threshold_us", "value": args.itl_max_threshold_us},
                {"section": "inferloop_agent_credit", "key": "itl_p_max", "value": args.itl_p_max},
                {"section": "inferloop_openai_gateway", "key": "listen_ip", "value": "0.0.0.0"},
                {"section": "inferloop_openai_gateway", "key": "listen_port", "value": 8080},
                {"section": "inferloop_openai_gateway", "key": "enable_https", "value": 0},
                {"section": "inferloop_openai_gateway", "key": "model_name", "value": "inferloop-default"},
            ],
        )

        for server_host in server_hosts:
            remote_kill_conflicting_gpu_processes(ssh_key, args.ssh_user, server_host)
            if args.force_runtime_sync:
                remote_sync_runtime_artifacts(
                    ssh_key,
                    args.ssh_user,
                    server_host,
                    args.server_build_root,
                    args.server_work_root,
                    binaries=["inferloop_server"],
                    copy_plugin=True,
                )
        remote_kill_processes(ssh_key, args.ssh_user, args.agent_host, "inferloop_agent")
        if args.force_runtime_sync and args.agent_build_root:
            remote_sync_runtime_artifacts(
                ssh_key,
                args.ssh_user,
                args.agent_host,
                args.agent_build_root,
                args.agent_work_root,
                binaries=["inferloop_agent"],
                copy_plugin=False,
            )

        for idx, server_host in enumerate(server_hosts):
            remote_start_process(
                ssh_key,
                args.ssh_user,
                server_host,
                args.server_work_root,
                "inferloop_server",
                f"{args.server_work_root}/sweep_server{idx}_stdout.log",
            )
            remote_wait_for_listen(ssh_key, args.ssh_user, server_host, 6001, args.startup_timeout_s)

        remote_start_process(
            ssh_key,
            args.ssh_user,
            args.agent_host,
            args.agent_work_root,
            "inferloop_agent",
            f"{args.agent_work_root}/sweep_agent_stdout.log",
        )
        remote_wait_for_listen(ssh_key, args.ssh_user, args.agent_host, 5999, 30)
        for server_private_ip in server_private_ips:
            remote_wait_for_connection(
                ssh_key,
                args.ssh_user,
                args.agent_host,
                f"{server_private_ip}:6001",
                30,
            )

        # --- Warmup phase ---
        if args.warmup_requests > 0:
            warmup_tick_ms = max(1, int(round(1000.0 / float(args.warmup_rate))))
            print(f"\n[warmup] Sending {args.warmup_requests} warmup requests at rate={args.warmup_rate} rps ...")
            ssh_run(
                ssh_key, args.ssh_user, args.agent_host,
                f"rm -f {shlex.quote(args.agent_work_root)}/results.csv",
                capture=True, check=True,
            )
            remote_run_openai_client(
                ssh_key, args.ssh_user, args.agent_host, args.agent_work_root,
                total_requests=args.warmup_requests,
                tick_ms=warmup_tick_ms,
                max_new_tokens=args.max_new_tokens,
                prompt_mean=args.prompt_mean,
                prompt_stddev=args.prompt_stddev,
                csv_output=f"{args.agent_work_root}/results.csv",
                remote_log_path=f"{args.agent_work_root}/sweep_warmup.log",
                timeout_s=args.client_timeout_s,
            )
            remote_wait_for_results(
                ssh_key, args.ssh_user, args.agent_host,
                f"{args.agent_work_root}/results.csv",
                args.warmup_requests, args.client_timeout_s,
            )
            print(f"[warmup] Done, discarding {args.warmup_requests} warmup results.")
            time.sleep(2.0)

        for rate in rates:
            tick_ms = max(1, int(round(1000.0 / float(rate))))
            ssh_run(
                ssh_key,
                args.ssh_user,
                args.agent_host,
                f"rm -f {shlex.quote(args.agent_work_root)}/results.csv",
                capture=True,
                check=True,
            )
            gpu_csv_remote = f"{args.server_work_root}/gpu_telemetry_rate_{rate}.csv"
            for server_host in server_hosts:
                remote_start_gpu_monitor(ssh_key, args.ssh_user, server_host, gpu_csv_remote)
            remote_client_log = f"{args.agent_work_root}/sweep_client_rate_{rate}.log"
            remote_run_openai_client(
                ssh_key, args.ssh_user, args.agent_host, args.agent_work_root,
                total_requests=args.requests_per_rate,
                tick_ms=tick_ms,
                max_new_tokens=args.max_new_tokens,
                prompt_mean=args.prompt_mean,
                prompt_stddev=args.prompt_stddev,
                csv_output=f"{args.agent_work_root}/results.csv",
                remote_log_path=remote_client_log,
                timeout_s=args.client_timeout_s,
            )
            remote_wait_for_results(
                ssh_key,
                args.ssh_user,
                args.agent_host,
                f"{args.agent_work_root}/results.csv",
                args.requests_per_rate,
                args.client_timeout_s,
            )
            time.sleep(1.0)

            for idx, server_host in enumerate(server_hosts):
                remote_stop_gpu_monitor(ssh_key, args.ssh_user, server_host, gpu_csv_remote)
                try:
                    scp_from(
                        ssh_key, args.ssh_user, server_host,
                        gpu_csv_remote,
                        out_dir / f"gpu_telemetry_rate_{rate}_server{idx}.csv",
                    )
                except subprocess.CalledProcessError:
                    print(f"[warn] failed to fetch gpu telemetry from {server_host}")

            raw_csv = out_dir / f"results_rate_{rate}.csv"
            scp_from(
                ssh_key,
                args.ssh_user,
                args.agent_host,
                f"{args.agent_work_root}/results.csv",
                raw_csv,
            )
            client_log = out_dir / f"client_rate_{rate}.log"
            scp_from(
                ssh_key,
                args.ssh_user,
                args.agent_host,
                remote_client_log,
                client_log,
            )
            diag_dir = out_dir / f"diag_rate_{rate}"
            for idx, server_host in enumerate(server_hosts):
                copy_remote_service_logs(
                    ssh_key,
                    args.ssh_user,
                    server_host,
                    args.server_work_root,
                    "server",
                    diag_dir,
                    f"rate_{rate}_server{idx}",
                    stdout_path=f"{args.server_work_root}/sweep_server{idx}_stdout.log",
                )
            copy_remote_service_logs(
                ssh_key,
                args.ssh_user,
                args.agent_host,
                args.agent_work_root,
                "agent",
                diag_dir,
                f"rate_{rate}",
                stdout_path=f"{args.agent_work_root}/sweep_agent_stdout.log",
            )

            rows = load_csv_rows(raw_csv)
            summary = summarize_results(rows)
            writer.writerow(
                [
                    rate,
                    summary["total"],
                    summary["ok"],
                    summary["non_ok"],
                    summary["preempted"],
                    summary["kv_overflow_reject"],
                    summary["decode_fail"],
                    summary["send_fail"],
                    summary["queue_timeout"],
                    summary["queue_full"],
                    summary["deadline_exceeded"],
                    summary["other_fail"],
                    summary["admit_wait_p50_us"],
                    summary["admit_wait_p99_us"],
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
                f"[done] rate={rate} ok={summary['ok']} non_ok={summary['non_ok']} "
                f"ttft_p99={summary['ttft_p99_us']}us e2e_p99={summary['e2e_p99_us']}us"
            )

    print(f"[ok] summary written: {summary_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
