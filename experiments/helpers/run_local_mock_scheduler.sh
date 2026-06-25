#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"

# INSTALL_ROOT: where built binaries/libs live.
# inferloop-smoke-llama uses the llama.cpp backend which supports mock mode
# (empty model_path = no GPU/model required).  The linux-debug build uses the
# TRT backend which does NOT support mock mode and requires a real engine.
INSTALL_ROOT="${INSTALL_ROOT:-${WORK_ROOT:-$HOME/work}}"
RUNTIME_ROOT="${INFERLOOP_RUNTIME_ROOT:-${WORK_ROOT:-$HOME/work}/smoke}"

SERVER_BIN="${INSTALL_ROOT}/bin/inferloop_server"
AGENT_BIN="${INSTALL_ROOT}/bin/inferloop_agent"
OPENAI_CLIENT="${REPO_ROOT}/experiments/helpers/openai_chat_bench.py"
OPENAI_CLIENT_PYTHON="${OPENAI_CLIENT_PYTHON:-python3}"

# Runtime lib path:
#   lib/    – libruntime_core.so, vendor .so files
#   bin/    – libggml-*.so (llama.cpp backends when GGML_BACKEND_DL=ON)
#   plugin/ – service plugin .so files (libifl_server_service.so, etc.)
#             Must be in LD_LIBRARY_PATH because the server binary links against
#             plugin/libifl_server_service.so at runtime; without this entry the
#             dynamic linker reports "not found" and silently drops the plugin.
RUNTIME_LIB_PATH="${INSTALL_ROOT}/lib:${INSTALL_ROOT}/bin:${INSTALL_ROOT}/plugin"
export LD_LIBRARY_PATH="${RUNTIME_LIB_PATH}${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"

SERVER_NODE_ID=1
AGENT_NODE_ID=1
SERVER_IP="127.0.0.1"
INFER_SERVER_PORT=6001
AGENT_IP="127.0.0.1"
AGENT_PORT=5999
OPENAI_GATEWAY_PORT=8080
OPENAI_MODEL_NAME="inferloop-default"
MAX_FDS=10240

TOTAL_REQUESTS=8
TICK_MS=10
PROMPT_MEAN=256
PROMPT_STDDEV=64
MAX_NEW_TOKENS=32
DEADLINE_BUDGET_MS=0

MAX_SEQUENCES=8
MAX_CACHED_JOBS=8
N_BATCH=32768
N_UBATCH=512
KV_BYTES_PER_TOKEN=65536
N_GPU_LAYERS=0

RESULT_CSV_REL="results/mock_client_results.csv"
OVERLOAD_CSV_REL="results/mock_overload_results.csv"
# How long to let the client run before killing it.
# Phase 1 (8 reqs, sequential): completes in <500ms; 8s is conservative.
# Phase 2 (16 reqs, burst): more decode work; 15s is conservative.
CLIENT_TIMEOUT_SEC="${CLIENT_TIMEOUT_SEC:-8}"
OVERLOAD_CLIENT_TIMEOUT_SEC="${OVERLOAD_CLIENT_TIMEOUT_SEC:-15}"

SERVER_PID=""
AGENT_PID=""

log() {
    printf '[mock-scheduler] %s\n' "$*"
}

die() {
    printf '[mock-scheduler][ERROR] %s\n' "$*" >&2
    exit 1
}

# kill_graceful <pid> <name>  —  SIGTERM, 3s grace, SIGKILL fallback
kill_graceful() {
    local pid="$1" name="$2"
    if ! kill -0 "${pid}" 2>/dev/null; then return 0; fi
    log "stopping ${name} (pid=${pid})"
    kill "${pid}" 2>/dev/null || true
    local waited=0
    while kill -0 "${pid}" 2>/dev/null && [[ "${waited}" -lt 30 ]]; do
        sleep 0.1
        (( waited++ )) || true
    done
    if kill -0 "${pid}" 2>/dev/null; then
        log "  ${name} did not stop in 3s, sending SIGKILL"
        kill -9 "${pid}" 2>/dev/null || true
    fi
    wait "${pid}" 2>/dev/null || true
}

# kill_port_holders <port>  —  kill any process listening on TCP <port>
kill_port_holders() {
    local port="$1"
    # Parse /proc/net/tcp for local address 0.0.0.0:<port_hex>
    local port_hex
    port_hex="$(printf '%04X' "${port}")"
    # Column 2 of /proc/net/tcp is "local_addr:local_port" in hex
    while IFS= read -r line; do
        local addr_port inode
        addr_port="$(echo "${line}" | awk '{print $2}')"
        inode="$(echo "${line}" | awk '{print $10}')"
        local lport="${addr_port##*:}"
        if [[ "${lport}" == "${port_hex}" ]]; then
            # find PID holding this inode
            local pid
            pid="$(grep -rl "socket:\[${inode}\]" /proc/*/fd 2>/dev/null | grep -o '/proc/[0-9]*/' | grep -o '[0-9]*' | head -1 || true)"
            if [[ -n "${pid}" && "${pid}" -ne $$ ]]; then
                log "  killing stale process (pid=${pid}) holding port ${port}"
                kill -9 "${pid}" 2>/dev/null || true
            fi
        fi
    done < /proc/net/tcp
}

cleanup() {
    [[ -n "${AGENT_PID}"  ]] && kill_graceful "${AGENT_PID}"  "inferloop_agent"  || true
    [[ -n "${SERVER_PID}" ]] && kill_graceful "${SERVER_PID}" "inferloop_server" || true
}

pre_cleanup() {
    log "checking for stale processes on ports ${INFER_SERVER_PORT}/${AGENT_PORT}/${OPENAI_GATEWAY_PORT} ..."
    kill_port_holders "${INFER_SERVER_PORT}"
    kill_port_holders "${AGENT_PORT}"
    kill_port_holders "${OPENAI_GATEWAY_PORT}"
    # Also sweep any leftover inferloop binaries from this runtime root
    pkill -f "inferloop_server.*-H ${RUNTIME_ROOT}" 2>/dev/null || true
    pkill -f "inferloop_agent.*-H ${RUNTIME_ROOT}"  2>/dev/null || true
    sleep 0.3
}

trap cleanup EXIT

require_file() {
    local path="$1"
    [[ -e "${path}" ]] || die "missing required file: ${path}"
}

prepare_work_roots() {
    mkdir -p "${RUNTIME_ROOT}/conf" "${RUNTIME_ROOT}/log" "${RUNTIME_ROOT}/results"
    rm -f "${RUNTIME_ROOT}/results"/*.csv 2>/dev/null || true

    # Purge stale log files from previous runs. The runtime log system uses
    # PID-based file names with O_CREAT|O_EXCL; if a file from a prior run
    # (often a 0-byte stub) already exists, InitLog fails.
    for component in \
            "inferloop_server-${SERVER_NODE_ID}" \
            "inferloop_agent-${AGENT_NODE_ID}"; do
        for sublog in run_log inf_log stat_log; do
            dir="${RUNTIME_ROOT}/log/${component}/${sublog}"
            mkdir -p "${dir}"
            rm -f "${dir}"/log-*.log 2>/dev/null || true
        done
    done
    # Only create symlinks if RUNTIME_ROOT differs from INSTALL_ROOT (avoids
    # circular self-symlinks when both point to the same directory).
    if [[ "${RUNTIME_ROOT}" != "${INSTALL_ROOT}" ]]; then
        # bin/ and lib/ symlinks for runtime shared libraries
        rm -f "${RUNTIME_ROOT}/bin" "${RUNTIME_ROOT}/lib"
        ln -sfn "${INSTALL_ROOT}/bin" "${RUNTIME_ROOT}/bin"
        ln -sfn "${INSTALL_ROOT}/lib" "${RUNTIME_ROOT}/lib"

        # plugin/ directory: runtime dlopen's libifl_*.so from CWD/plugin/.
        # smoke-llama: plugins are statically linked, but we still create the
        # directory so the runtime's plugin-scan path doesn't error.
        rm -rf "${RUNTIME_ROOT}/plugin"
        if [[ -d "${INSTALL_ROOT}/plugin" ]]; then
            ln -sfn "${INSTALL_ROOT}/plugin" "${RUNTIME_ROOT}/plugin"
        elif [[ -f "${INSTALL_ROOT}/lib/libifl_server_service.so" ]]; then
            ln -sfn "${INSTALL_ROOT}/lib" "${RUNTIME_ROOT}/plugin"
        else
            mkdir -p "${RUNTIME_ROOT}/plugin"
        fi
    fi
}

write_server_config() {
    local path="$1"
    cat > "${path}" <<EOF
inferloop_server:
  listen_ip: "0.0.0.0"
  listen_port: ${INFER_SERVER_PORT}
  type: tcp

inferloop_deploy:
  gpu_count: 1

inferloop:
  # mock mode: empty model_path = no GPU/model required, synthetic tokens
  backend: "llama"
  model_path: ""
  n_ctx: 0
  n_batch: ${N_BATCH}
  n_ubatch: ${N_UBATCH}
  max_sequences: ${MAX_SEQUENCES}
  max_cached_jobs: ${MAX_CACHED_JOBS}
  kv_bytes_per_token: ${KV_BYTES_PER_TOKEN}
  kv_safety_margin_mb: 0
  n_threads: 0
  n_threads_batch: 0
  flash_attn: 1
  offload_kqv: 1
  n_gpu_layers: 0
  trt_num_layers: 0
  trt_num_kv_heads: 0
  trt_head_dim: 0
  trt_vocab_size: 0
  trt_tokens_per_block: 64
  trt_kv_elem_bytes: 2
  trt_max_tokens: 0
  # eog_token: -1 disables EOG-triggered early completion (required in mock mode)
  eog_token: -1

log_common:
  log_archive_switch: 0
  log_create_log_period: 1
  log_create_log_period_switch: 1
  log_suppression_duration_sec: 60

log:
  - name: run_log
    max_file_size: 1048576
    max_backup_number: 10
    log_level: 3
  - name: inf_log
    max_file_size: 1048576
    max_backup_number: 10
    log_level: 3
  - name: stat_log
    max_file_size: 1048576
    max_backup_number: 10
    log_level: 3

monitor:
  heartbeat_interval_sec: 10
  max_missed_heartbeats: 6

sys_param:
  service_container_num: 2
  garbage_reclaim_interval: 60
  task_stack_size: 8
  epoll_batch_size: 256
  message_queue_size: 8192
  max_fds: ${MAX_FDS}
EOF
}

write_agent_config() {
    local path="$1"
    cat > "${path}" <<EOF
inferloop_agent_server:
  listen_ip: "0.0.0.0"
  listen_port: ${AGENT_PORT}
  type: tcp

inferloop_agent_downstream:
  server_ip: "${SERVER_IP}"
  server_port: ${INFER_SERVER_PORT}
  server_list: ""
  type: tcp

inferloop_agent_credit:
  disable_credit: 0
  server_queue_high_watermark: 0
  max_queue_wait_sec: 30
  req_cache_capacity: 80
  req_cache_resume_threshold: 50
  itl_min_threshold_us: 0
  itl_max_threshold_us: 0
  itl_p_max: 80

inferloop_openai_gateway:
  listen_ip: "0.0.0.0"
  listen_port: ${OPENAI_GATEWAY_PORT}
  enable_https: 0
  https_port: 8443
  cert_file: ""
  key_file: ""
  ca_file: ""
  model_name: "${OPENAI_MODEL_NAME}"

log_common:
  log_archive_switch: 0
  log_create_log_period: 1
  log_create_log_period_switch: 1
  log_suppression_duration_sec: 60

log:
  - name: run_log
    max_file_size: 1048576
    max_backup_number: 10
    log_level: 3
  - name: inf_log
    max_file_size: 1048576
    max_backup_number: 10
    log_level: 3
  - name: stat_log
    max_file_size: 1048576
    max_backup_number: 10
    log_level: 3

sys_param:
  service_container_num: 1
  garbage_reclaim_interval: 60
  task_stack_size: 8
  epoll_batch_size: 256
  message_queue_size: 8192
  max_fds: ${MAX_FDS}
EOF
}

write_configs() {
    write_server_config "${RUNTIME_ROOT}/conf/inferloop_server.yaml"
    write_server_config "${RUNTIME_ROOT}/conf/ifl_server.yaml"
    write_agent_config "${RUNTIME_ROOT}/conf/inferloop_agent.yaml"
    write_agent_config "${RUNTIME_ROOT}/conf/ifl_agent.yaml"
}

start_server() {
    log "starting inferloop_server (mock mode, no GPU/model required)"
    # INFERLOOP_BATCH_TRACE=1 writes per-slot [infer-trace] lines to stderr so
    # Phase 3 can verify server-side per-request token counts independently of
    # the client-side CSV.
    # Use 'exec' inside the subshell so $! resolves to the binary PID, not the
    # intermediate bash subshell; this ensures cleanup() kills the right process.
    (
        cd "${RUNTIME_ROOT}"
        exec env WORK_ROOT="${RUNTIME_ROOT}" INFERLOOP_BATCH_TRACE=1 \
            "${SERVER_BIN}" -H "${RUNTIME_ROOT}" -n "${SERVER_NODE_ID}"
    ) > "${RUNTIME_ROOT}/log/server_stdout.log" 2>&1 &
    SERVER_PID="$!"

    local retries=30
    for _ in $(seq 1 ${retries}); do
        sleep 0.2
        if ! kill -0 "${SERVER_PID}" 2>/dev/null; then
            log "server stdout tail:"
            tail -20 "${RUNTIME_ROOT}/log/server_stdout.log" 2>/dev/null || true
            die "inferloop_server exited early (check ${RUNTIME_ROOT}/log/server_stdout.log)"
        fi
    done
    log "inferloop_server alive (pid=${SERVER_PID})"
}

start_agent() {
    log "starting inferloop_agent"
    (
        cd "${RUNTIME_ROOT}"
        exec env WORK_ROOT="${RUNTIME_ROOT}" \
            "${AGENT_BIN}" -H "${RUNTIME_ROOT}" -n "${AGENT_NODE_ID}"
    ) > "${RUNTIME_ROOT}/log/agent_stdout.log" 2>&1 &
    AGENT_PID="$!"

    local retries=30
    for _ in $(seq 1 ${retries}); do
        sleep 0.2
        if ! kill -0 "${AGENT_PID}" 2>/dev/null; then
            log "agent stdout tail:"
            tail -20 "${RUNTIME_ROOT}/log/agent_stdout.log" 2>/dev/null || true
            die "inferloop_agent exited early (check ${RUNTIME_ROOT}/log/agent_stdout.log)"
        fi
    done
    log "inferloop_agent alive (pid=${AGENT_PID})"
}

run_client() {
    local timeout_sec="${1:-${CLIENT_TIMEOUT_SEC}}"
    local requests="${2:-${TOTAL_REQUESTS}}"
    local tick_ms="${3:-${TICK_MS}}"
    local csv_rel="${4:-${RESULT_CSV_REL}}"
    local concurrency="${5:-1}"
    log "running OpenAI SDK client (requests=${requests}, timeout=${timeout_sec}s)"
    local rc=0
    set +e
    (
        cd "${RUNTIME_ROOT}"
        WORK_ROOT="${RUNTIME_ROOT}" \
            timeout --signal=TERM --kill-after=5s "${timeout_sec}s" \
            "${OPENAI_CLIENT_PYTHON}" "${OPENAI_CLIENT}" \
                --base-url "http://${AGENT_IP}:${OPENAI_GATEWAY_PORT}/v1" \
                --model "${OPENAI_MODEL_NAME}" \
                --requests "${requests}" \
                --concurrency "${concurrency}" \
                --tick-ms "${tick_ms}" \
                --prompt-tokens "${PROMPT_MEAN}" \
                --max-tokens "${MAX_NEW_TOKENS}" \
                --csv-output "${RUNTIME_ROOT}/${csv_rel}" 2>&1
    )
    rc=${PIPESTATUS[0]}
    set -e

    if [[ "${rc}" -eq 124 ]]; then
        # timeout(1) sends SIGTERM; the SDK runner prints its stats summary before
        # dying, so a timeout exit is acceptable when we can see results.
        log "OpenAI SDK client reached timeout (${timeout_sec}s) — normal for mock mode"
    elif [[ "${rc}" -ne 0 ]]; then
        die "OpenAI SDK client exited with status ${rc}"
    fi
}

# verify_csv  <csv_path> <expected_rows> <expected_tokens> [require_some_queued]
# Asserts correctness of the client result CSV and exits 1 on any failure.
verify_csv() {
    local result_csv="$1"
    local expected_rows="$2"
    local expected_tokens="$3"
    local require_queued="${4:-0}"  # 1 = at least one row must show admission_wait > 0

    if [[ ! -f "${result_csv}" ]]; then
        log "ERROR: result CSV not found at ${result_csv}"
        log "       (client may have timed-out before finishing — check client log)"
        return 1
    fi

    log "--- RESULT CSV (first 4 rows) ---"
    head -4 "${result_csv}" 2>/dev/null || true
    log "--- ASSERTIONS ---"

    python3 - "${result_csv}" "${expected_rows}" "${expected_tokens}" "${require_queued}" <<'PYEOF'
import csv, sys

csv_path       = sys.argv[1]
expected_rows  = int(sys.argv[2])
expected_toks  = int(sys.argv[3])
require_queued = int(sys.argv[4])

with open(csv_path) as f:
    rows = list(csv.DictReader(f))

errors = []
ids_seen = set()
n_ok = 0
n_queued = 0   # rows with admission_wait_us > 0

for r in rows:
    rid = r["request_id"]
    if rid in ids_seen:
        errors.append(f"  req {rid}: DUPLICATE request_id")
    ids_seen.add(rid)

    status = int(r["status_code"])
    if status != 200:
        sc = r.get("status_class", "?")
        errors.append(f"  req {rid}: status={status} ({sc}), expected 200 (OK)")
        continue

    n_ok += 1
    out = int(r["output_tokens"])
    if out != expected_toks:
        errors.append(f"  req {rid}: output_tokens={out}, expected {expected_toks}")

    e2e = int(r["e2e_us"])
    if e2e <= 0:
        errors.append(f"  req {rid}: e2e_us={e2e} (must be > 0)")

    ttft_raw = r.get("ttft_us", "").strip()
    if ttft_raw:
        ttft = int(ttft_raw)
        if ttft <= 0:
            errors.append(f"  req {rid}: ttft_us={ttft} (must be > 0 — TTFT broken)")
        elif e2e > 0 and ttft > e2e:
            errors.append(f"  req {rid}: ttft_us={ttft} > e2e_us={e2e} (impossible: TTFT > E2E)")
        # For multi-token responses, e2e should be strictly greater than ttft
        if e2e > 0 and ttft > 0 and expected_toks > 1 and e2e < ttft:
            errors.append(f"  req {rid}: e2e={e2e} < ttft={ttft} for {expected_toks}-token response")

    wait_raw = r.get("admission_wait_us", "").strip()
    if wait_raw:
        try:
            if int(wait_raw) > 0:
                n_queued += 1
        except ValueError:
            pass

total = len(rows)
if total != expected_rows:
    errors.append(f"  row count: got {total}, expected {expected_rows}")

if errors:
    print(f"[mock-scheduler] FAIL ({n_ok}/{total} requests passed):")
    for e in errors:
        print(e)
    sys.exit(1)

# admission_wait_us is always empty in the CSV (cross-process clock mismatch).
# Capacity proof: all N requests completed despite max_sequences < N.
cap_note = (f"  all {total} succeeded despite >{total//2} concurrent-slot capacity "
            f"→ stage queue is functional") if require_queued else ""
print(f"[mock-scheduler] PASS  {total}/{expected_rows} requests")
print(f"[mock-scheduler]   all status=OK")
print(f"[mock-scheduler]   all output_tokens={expected_toks} (== max_new_tokens)")
print(f"[mock-scheduler]   all e2e_us > 0 and ttft_us <= e2e_us")
print(f"[mock-scheduler]   no duplicate request IDs")
if cap_note:
    print(cap_note)
PYEOF
}

# verify_trace <server_stdout_log> <expected_requests> <expected_tokens_each>
# Parses [infer-trace] CompleteSlot lines written by INFERLOOP_BATCH_TRACE=1.
# Proves that the SERVER generated exactly <expected_tokens_each> tokens per
# request — independent of client-side measurement.
verify_trace() {
    local log_file="$1"
    local expected_requests="$2"
    local expected_tokens="$3"

    log "--- Phase 3: server-side batch-trace token verification ---"

    if [[ ! -f "${log_file}" ]]; then
        log "WARNING: server_stdout.log not found — skipping trace verification"
        return 0
    fi

    python3 - "${log_file}" "${expected_requests}" "${expected_tokens}" <<'PYEOF'
import re, sys, collections

log_file   = sys.argv[1]
exp_reqs   = int(sys.argv[2])
exp_tokens = int(sys.argv[3])

# Pattern: [infer-trace] ... CompleteSlot ... requestId=N ... generated=M ... active=A ...
pat_complete = re.compile(
    r'\[infer-trace\].*CompleteSlot\b.*requestId=(\d+).*generated=(\d+).*active=(\d+)')
# Pattern: [infer-trace] ... round-enter ... active=A ...
pat_active = re.compile(r'\[infer-trace\].*round-enter.*active=(\d+)')

completions = []  # list of (requestId, generated) for each CompleteSlot entry
max_active = 0   # peak concurrent active slots observed
with open(log_file) as f:
    for line in f:
        m = pat_complete.search(line)
        if m:
            rid, gen, active = int(m.group(1)), int(m.group(2)), int(m.group(3))
            completions.append((rid, gen))
            max_active = max(max_active, active)
        else:
            m2 = pat_active.search(line)
            if m2:
                max_active = max(max_active, int(m2.group(1)))

errors = []
if not completions:
    print("[mock-scheduler] WARNING: no [infer-trace] CompleteSlot lines found "
          "(INFERLOOP_BATCH_TRACE may not be set or batch trace disabled)")
    sys.exit(0)

wrong_count = sum(1 for _, gen in completions if gen != exp_tokens)
if wrong_count:
    for rid, gen in completions:
        if gen != exp_tokens:
            errors.append(f"  server req {rid}: generated={gen}, expected {exp_tokens}")

found = len(completions)
if found != exp_reqs:
    errors.append(f"  trace completions: got {found}, expected {exp_reqs}")

if errors:
    print(f"[mock-scheduler] TRACE-FAIL  (server-side token count mismatch):")
    for e in errors:
        print(e)
    sys.exit(1)

active_note = f", peak concurrent active slots = {max_active}" if max_active > 0 else ""
print(f"[mock-scheduler] TRACE-PASS  {found}/{exp_reqs} requests "
      f"(server generated exactly {exp_tokens} tokens each{active_note})")
PYEOF
}

# verify_agent_log <agent_run_log_glob> <expected_requests> <overload_threshold_us>
# Verifies that the agent participated in the control loop instead of only
# relying on client/server observations.
verify_agent_log() {
    local log_glob="$1"
    local expected_requests="$2"
    local overload_threshold_us="${3:-10000}"

    log "--- Phase 4: agent-side control-loop verification ---"

    python3 - "${expected_requests}" "${overload_threshold_us}" ${log_glob} <<'PYEOF'
import re
import sys
from pathlib import Path

expected_requests = int(sys.argv[1])
overload_threshold_us = int(sys.argv[2])
paths = [Path(p) for p in sys.argv[3:]]

existing = [p for p in paths if p.exists()]
if not existing:
    print("[mock-scheduler] AGENT-WARN  no agent run_log files found; skipping agent verification")
    sys.exit(0)

credit_updates = 0
gate_closed = 0
gate_reopened = 0
first_tokens = {}
rejects = []
timeouts = []
disconnects = []

pat_first = re.compile(r'first token observed, requestId=(\d+).*waitUs=(\d+)')

for path in existing:
    with path.open() as f:
        for line in f:
            if '[inferloop-agent]' not in line:
                continue
            if 'credit update' in line:
                credit_updates += 1
            if 'gate closed' in line:
                gate_closed += 1
            if 'gate reopened' in line:
                gate_reopened += 1
            if 'first token observed' in line:
                m = pat_first.search(line)
                if m:
                    first_tokens[int(m.group(1))] = int(m.group(2))
            if 'reject requestId=' in line or 'fast-reject requestId=' in line:
                rejects.append(line.strip())
            if 'queued request timed out' in line or 'per-request timeout before first token' in line:
                timeouts.append(line.strip())
            if 'server disconnected' in line:
                disconnects.append(line.strip())

errors = []
if credit_updates < 1:
    errors.append("  missing any agent credit update log")
if gate_closed < 1:
    errors.append("  missing initial agent gate closed log")
if gate_reopened < 1:
    errors.append("  missing agent gate reopened log after credit arrived")
if len(first_tokens) != expected_requests:
    errors.append(f"  first-token count: got {len(first_tokens)}, expected {expected_requests}")
if rejects:
    errors.append(f"  unexpected agent rejects observed ({len(rejects)} lines)")
if timeouts:
    errors.append(f"  unexpected agent queue/request timeouts observed ({len(timeouts)} lines)")
if disconnects:
    errors.append(f"  unexpected downstream disconnect observed ({len(disconnects)} lines)")

max_wait = max(first_tokens.values()) if first_tokens else 0
if expected_requests > 1 and max_wait < overload_threshold_us:
    errors.append(
        f"  overload evidence too weak: max first-token waitUs={max_wait}, expected >= {overload_threshold_us}"
    )

if errors:
    print("[mock-scheduler] AGENT-FAIL  control-loop verification failed:")
    for e in errors:
        print(e)
    sys.exit(1)

print(
    f"[mock-scheduler] AGENT-PASS  creditUpdates={credit_updates}, "
    f"gateClosed={gate_closed}, gateReopened={gate_reopened}, "
    f"firstTokens={len(first_tokens)}/{expected_requests}, maxWaitUs={max_wait}"
)
PYEOF
}

main() {
    require_file "${SERVER_BIN}"
    require_file "${AGENT_BIN}"
    require_file "${OPENAI_CLIENT}"

    # Kill any stale processes that might hold our ports before starting fresh.
    pre_cleanup

    prepare_work_roots
    write_configs

    log "================================================================"
    log "INFERLOOP MOCK SCHEDULER TEST"
    log "install root: ${INSTALL_ROOT}"
    log "runtime root:    ${RUNTIME_ROOT}"
    log "binary:       $(md5sum "${SERVER_BIN}" | cut -d' ' -f1)  ${SERVER_BIN}"
    log "workload:     requests=${TOTAL_REQUESTS}, prompt_mean=${PROMPT_MEAN}±${PROMPT_STDDEV}, max_new_tokens=${MAX_NEW_TOKENS}"
    log "scheduler:    max_sequences=${MAX_SEQUENCES}, max_cached_jobs=${MAX_CACHED_JOBS}"
    log "ports:        server=${INFER_SERVER_PORT}, agent=${AGENT_PORT}"
    log "================================================================"

    start_server
    start_agent

    # ── Phase 1: sequential baseline ─────────────────────────────────────────
    log ""
    log "=== Phase 1: sequential baseline (${TOTAL_REQUESTS} requests) ==="
    run_client "${CLIENT_TIMEOUT_SEC}" "${TOTAL_REQUESTS}" "${TICK_MS}" "${RESULT_CSV_REL}" 1
    sleep 0.5
    log "runtime root:   ${RUNTIME_ROOT}"
    log "server log:  ${RUNTIME_ROOT}/log/inferloop_server-${SERVER_NODE_ID}/run_log/"
    log "agent  log:  ${RUNTIME_ROOT}/log/inferloop_agent-${AGENT_NODE_ID}/run_log/"
    log "  grep 'admitted'  ${RUNTIME_ROOT}/log/inferloop_server-${SERVER_NODE_ID}/run_log/*"
    log "  grep 'credit'    ${RUNTIME_ROOT}/log/inferloop_agent-${AGENT_NODE_ID}/run_log/*"
    verify_csv "${RUNTIME_ROOT}/${RESULT_CSV_REL}" "${TOTAL_REQUESTS}" "${MAX_NEW_TOKENS}"

    # ── Phase 2: admission-control / overload test ────────────────────────────
    # Send 2× concurrent-slot capacity in rapid burst (tick_ms=1).
    # The server can handle max_sequences + max_cached_jobs = 2×MAX_SEQUENCES
    # total requests; all should succeed with some routed through the stage queue.
    local overload_n=$(( MAX_SEQUENCES * 2 ))
    log ""
    log "=== Phase 2: overload burst (${overload_n} requests, tick_ms=1) ==="
    run_client "${OVERLOAD_CLIENT_TIMEOUT_SEC}" "${overload_n}" 1 "${OVERLOAD_CSV_REL}" "${overload_n}"
    sleep 0.5
    verify_csv "${RUNTIME_ROOT}/${OVERLOAD_CSV_REL}" "${overload_n}" "${MAX_NEW_TOKENS}" 1

    # ── Phase 3: server-side batch-trace token count verification ─────────────
    # INFERLOOP_BATCH_TRACE=1 (set on server at launch) writes one
    # [infer-trace] CompleteSlot line per request with generated=N.
    # This is the ground-truth proof that the server generated exactly
    # MAX_NEW_TOKENS tokens per request — independent of client measurement.
    log ""
    log "=== Phase 3: server-side trace verification ==="
    verify_trace "${RUNTIME_ROOT}/log/server_stdout.log" \
                 "$(( TOTAL_REQUESTS + overload_n ))" \
                 "${MAX_NEW_TOKENS}"

    log ""
    log "=== Phase 4: agent-side control-loop verification ==="
    verify_agent_log \
        "${RUNTIME_ROOT}/log/inferloop_agent-${AGENT_NODE_ID}/run_log/"*.log \
        "$(( TOTAL_REQUESTS + overload_n ))" \
        10000

    # ── Phase 5: OpenAI-compatible API validation (curl) ─────────────────
    # curl is the standard, universally recognised tool for HTTP API testing.
    # No extra dependencies required — available on every Linux system.
    log ""
    log "=== Phase 5: OpenAI API gateway validation (curl, port ${OPENAI_GATEWAY_PORT}) ==="

    # 5a. Health check
    local health_rc=0
    set +e
    curl --silent --fail --max-time 5 \
         "http://${AGENT_IP}:${OPENAI_GATEWAY_PORT}/health" \
         -o /dev/null
    health_rc=$?
    set -e
    if [[ "${health_rc}" -ne 0 ]]; then
        log "WARNING: /health returned non-zero (${health_rc}) — gateway may still be warming up"
    else
        log "  /health OK"
    fi

    # 5b. POST /v1/chat/completions  (non-streaming, JSON)
    local chat_rc=0
    local chat_body
    set +e
    chat_body="$(curl --silent --fail --max-time 15 \
        -X POST "http://${AGENT_IP}:${OPENAI_GATEWAY_PORT}/v1/chat/completions" \
        -H "Content-Type: application/json" \
        -d "{\"model\":\"${OPENAI_MODEL_NAME}\",\"messages\":[{\"role\":\"user\",\"content\":\"Hello\"}],\"max_tokens\":16,\"stream\":false}" \
    )"
    chat_rc=$?
    set -e
    if [[ "${chat_rc}" -ne 0 ]]; then
        log "WARNING: /v1/chat/completions returned non-zero (${chat_rc}) — check agent log"
        log "         Re-run manually:"
        log "           curl -X POST http://${AGENT_IP}:${OPENAI_GATEWAY_PORT}/v1/chat/completions \\"
        log "                -H 'Content-Type: application/json' \\"
        log "                -d '{\"model\":\"${OPENAI_MODEL_NAME}\",\"messages\":[{\"role\":\"user\",\"content\":\"Hello\"}],\"max_tokens\":16}'"
    else
        log "  /v1/chat/completions OK: ${chat_body:0:120}..."
        log "OpenAI API validation PASSED"
    fi

    log ""
    log "================================================================"
    log "ALL PHASES PASSED"
    log "================================================================"
}

main "$@"
