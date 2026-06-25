#!/usr/bin/env bash
# =============================================================================
# InferLoop community benchmark — run_bench.sh
#
# Measures TTFT, E2E latency, and throughput at multiple concurrency levels.
# Outputs a single copy-pasteable markdown table row for RESULTS.md.
#
# Usage:
#   bash benchmarks/run_bench.sh [options]
#
# Options (override via env vars):
#   INSTALL_ROOT     path to built binaries  (default: $WORK_ROOT or ~/work)
#   MODEL_PATH       path to GGUF model file (default: "" = mock mode)
#   BACKEND          backend name for display (default: auto-detect or "mock")
#   HARDWARE         hardware label           (default: "unknown — please set")
#   LEVELS           space-separated concurrency levels to test (default: "1 4 8 16 32")
#   MAX_NEW_TOKENS   output tokens per request (default: 128)
#   PROMPT_MEAN      mean prompt tokens        (default: 512)
#   REQUESTS_PER_LEVEL total requests per level (default: 64)
#
# Example — NVIDIA A100 with real model:
#   INSTALL_ROOT=$HOME/work \
#   MODEL_PATH=/models/Qwen2.5-7B-Instruct.Q4_0.gguf \
#   BACKEND=cuda-engine HARDWARE="NVIDIA A100 80G" \
#   bash benchmarks/run_bench.sh
#
# Example — Ascend 910B via cann-on-gpu (functional validation):
#   INSTALL_ROOT=$HOME/work \
#   BACKEND=ascend HARDWARE="Huawei Ascend 910B (cann-on-gpu)" \
#   bash benchmarks/run_bench.sh
#
# Example — mock mode (CI / no GPU):
#   bash benchmarks/run_bench.sh
# =============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

INSTALL_ROOT="${INSTALL_ROOT:-${WORK_ROOT:-$HOME/work}}"
MODEL_PATH="${MODEL_PATH:-}"
BACKEND="${BACKEND:-}"
HARDWARE="${HARDWARE:-unknown — please set HARDWARE=}"
LEVELS="${LEVELS:-1 4 8 16 32}"
MAX_NEW_TOKENS="${MAX_NEW_TOKENS:-128}"
PROMPT_MEAN="${PROMPT_MEAN:-512}"
REQUESTS_PER_LEVEL="${REQUESTS_PER_LEVEL:-64}"

SERVER_BIN="${INSTALL_ROOT}/bin/inferloop_server"
AGENT_BIN="${INSTALL_ROOT}/bin/inferloop_agent"
OPENAI_CLIENT="${REPO_ROOT}/experiments/helpers/openai_chat_bench.py"
OPENAI_CLIENT_PYTHON="${OPENAI_CLIENT_PYTHON:-python3}"
BENCH_ROOT="${INFERLOOP_BENCH_ROOT:-${WORK_ROOT:-$HOME/work}/benchmarks}"

export LD_LIBRARY_PATH="${INSTALL_ROOT}/lib:${INSTALL_ROOT}/bin${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"

# Auto-detect backend from binary name if not set
if [[ -z "${BACKEND}" ]]; then
    case "${INSTALL_ROOT}" in
        *cuda-engine*) BACKEND="cuda-engine" ;;
        *ascend*)      BACKEND="ascend" ;;
        *dcu*)         BACKEND="dcu" ;;
        *smoke-llama*) BACKEND="llama.cpp" ;;
        *)             [[ -z "${MODEL_PATH}" ]] && BACKEND="mock" || BACKEND="llama.cpp" ;;
    esac
fi

# Detect OS / GPU info if HARDWARE not set
if [[ "${HARDWARE}" == "unknown — please set HARDWARE=" ]]; then
    GPU_INFO="$(nvidia-smi --query-gpu=name,memory.total --format=csv,noheader 2>/dev/null | head -1 || true)"
    [[ -n "${GPU_INFO}" ]] && HARDWARE="NVIDIA ${GPU_INFO}" || HARDWARE="CPU-only (mock)"
fi

INFER_SERVER_PORT=6101
AGENT_PORT=6099
OPENAI_GATEWAY_PORT=6080
SERVER_PID=""
AGENT_PID=""

log() { printf '[bench] %s\n' "$*"; }
die() { printf '[bench][ERROR] %s\n' "$*" >&2; exit 1; }

cleanup() {
    [[ -n "${AGENT_PID}" ]]  && kill "${AGENT_PID}"  2>/dev/null || true
    [[ -n "${SERVER_PID}" ]] && kill "${SERVER_PID}" 2>/dev/null || true
}
trap cleanup EXIT

write_server_config() {
    local n_seq="$1" work="$2"
    cat > "${work}/conf/ifl_server.yaml" <<EOF
inferloop_server:
  listen_ip: "0.0.0.0"
  listen_port: ${INFER_SERVER_PORT}
  type: tcp
inferloop_deploy:
  gpu_count: 1
inferloop:
  backend: "llama"
  model_path: "${MODEL_PATH}"
  n_ctx: 0
  n_batch: 32768
  n_ubatch: 512
  max_sequences: ${n_seq}
  max_cached_jobs: ${n_seq}
  kv_bytes_per_token: 65536
  kv_safety_margin_mb: 0
  n_gpu_layers: $([ -z "${MODEL_PATH}" ] && echo 0 || echo 99)
  flash_attn: 1
  offload_kqv: 1
  n_threads: 0
  n_threads_batch: 0
  trt_num_layers: 0
  trt_num_kv_heads: 0
  trt_head_dim: 0
  trt_vocab_size: 0
  trt_tokens_per_block: 64
  trt_kv_elem_bytes: 2
  trt_max_tokens: 0
  trt_eog_token: -1
plugin:
  - name: ifl_server_service
    priority: 100
    enable: 1
log_common:
  log_archive_switch: 0
  log_create_log_period: 1
  log_create_log_period_switch: 1
  log_suppression_duration_sec: 60
log:
  - name: run_log
    max_file_size: 524288
    max_backup_number: 3
    log_level: 1
  - name: inf_log
    max_file_size: 524288
    max_backup_number: 3
    log_level: 1
  - name: stat_log
    max_file_size: 524288
    max_backup_number: 3
    log_level: 2
sys_param:
  service_container_num: 2
  garbage_reclaim_interval: 60
  task_stack_size: 8
  epoll_batch_size: 256
  message_queue_size: 8192
  max_fds: 10240
EOF
    # agent and client configs
    cat > "${work}/conf/ifl_agent.yaml" <<EOF
inferloop_agent_server:
  listen_ip: "0.0.0.0"
  listen_port: ${AGENT_PORT}
  type: tcp
inferloop_agent_downstream:
  server_ip: "127.0.0.1"
  server_port: ${INFER_SERVER_PORT}
  server_list: ""
  type: tcp
inferloop_agent_credit:
  disable_credit: 0
  server_queue_high_watermark: 0
  max_queue_wait_sec: 30
  req_cache_capacity: 256
  req_cache_resume_threshold: 128
  itl_min_threshold_us: 0
  itl_max_threshold_us: 0
  itl_p_max: 80
inferloop_openai_gateway:
  listen_ip: "0.0.0.0"
  listen_port: ${OPENAI_GATEWAY_PORT}
  enable_https: 0
  https_port: 6443
  model_name: "inferloop-default"
plugin:
  - name: ifl_agent_service
    priority: 100
    enable: 1
log_common:
  log_archive_switch: 0
  log_create_log_period: 1
  log_create_log_period_switch: 1
  log_suppression_duration_sec: 60
log:
  - name: run_log
    max_file_size: 524288
    max_backup_number: 3
    log_level: 1
  - name: inf_log
    max_file_size: 524288
    max_backup_number: 3
    log_level: 1
  - name: stat_log
    max_file_size: 524288
    max_backup_number: 3
    log_level: 2
sys_param:
  service_container_num: 1
  garbage_reclaim_interval: 60
  task_stack_size: 8
  epoll_batch_size: 256
  message_queue_size: 8192
  max_fds: 10240
EOF
}

run_one_level() {
    local n_seq="$1"
    local work="${BENCH_ROOT}/level_${n_seq}"
    mkdir -p "${work}/conf" "${work}/log" "${work}/results"

    # Purge stale logs
    for comp in "inferloop_server-1" "inferloop_agent-1"; do
        for sub in run_log inf_log stat_log; do
            d="${work}/log/${comp}/${sub}"; mkdir -p "${d}"; rm -f "${d}"/log-*.log 2>/dev/null || true
        done
    done

    rm -f "${work}/bin" "${work}/lib" "${work}/plugin"
    ln -sfn "${INSTALL_ROOT}/bin" "${work}/bin"
    ln -sfn "${INSTALL_ROOT}/lib" "${work}/lib"
    if [[ -d "${INSTALL_ROOT}/plugin" ]]; then
        ln -sfn "${INSTALL_ROOT}/plugin" "${work}/plugin"
    else
        mkdir -p "${work}/plugin"
    fi

    # tick_ms: target ~n_seq concurrent requests
    local tick_ms=$(( MAX_NEW_TOKENS * 50 / n_seq ))
    [[ ${tick_ms} -lt 1 ]] && tick_ms=1

    write_server_config "${n_seq}" "${work}"

    # Start server
    (cd "${work}" && WORK_ROOT="${work}" "${SERVER_BIN}" -H "${work}" -n 1 \
        > "${work}/log/server_stdout.log" 2>&1) &
    SERVER_PID="$!"
    for _ in $(seq 1 30); do
        sleep 0.2
        kill -0 "${SERVER_PID}" 2>/dev/null || die "server exited early"
    done

    # Start agent
    (cd "${work}" && WORK_ROOT="${work}" "${AGENT_BIN}" -H "${work}" -n 1 \
        > "${work}/log/agent_stdout.log" 2>&1) &
    AGENT_PID="$!"
    for _ in $(seq 1 30); do
        sleep 0.2
        kill -0 "${AGENT_PID}" 2>/dev/null || die "agent exited early"
    done

    # Run requests through the official OpenAI Python SDK, capture output.
    local client_out
    set +e
    client_out=$(cd "${work}" && WORK_ROOT="${work}" \
        timeout --signal=TERM --kill-after=5s 30s \
        "${OPENAI_CLIENT_PYTHON}" "${OPENAI_CLIENT}" \
            --base-url "http://127.0.0.1:${OPENAI_GATEWAY_PORT}/v1" \
            --model "inferloop-default" \
            --requests "${REQUESTS_PER_LEVEL}" \
            --concurrency "${n_seq}" \
            --tick-ms "${tick_ms}" \
            --prompt-tokens "${PROMPT_MEAN}" \
            --max-tokens "${MAX_NEW_TOKENS}" \
            --csv-output "${work}/results/bench.csv" 2>&1)
    set -e

    kill "${AGENT_PID}"  2>/dev/null || true; wait "${AGENT_PID}"  2>/dev/null || true; AGENT_PID=""
    kill "${SERVER_PID}" 2>/dev/null || true; wait "${SERVER_PID}" 2>/dev/null || true; SERVER_PID=""

    # Parse metrics from client output
    local tok_s ttft_p50 e2e_p50 sent recv
    tok_s=$(echo "${client_out}"    | grep "Approx tok/s"  | awk '{print $NF}')
    ttft_p50=$(echo "${client_out}" | grep "TTFT P50"       | awk '{print $NF}')
    e2e_p50=$(echo "${client_out}"  | grep "E2E P50"        | awk '{print $NF}')
    sent=$(echo "${client_out}"     | grep "Total sent"     | awk '{print $NF}')
    recv=$(echo "${client_out}"     | grep "Total received" | awk '{print $NF}')

    printf "| %-30s | %-25s | %5s | %6s | %6s | %9s | %8s | %s |\n" \
        "${HARDWARE}" "${BACKEND}" "${n_seq}" \
        "${ttft_p50:-N/A}" "${e2e_p50:-N/A}" "${tok_s:-N/A}" \
        "${recv:-0}/${sent:-0}" \
        "$(date +%Y-%m)"
}

# ===== Main =====
[[ -f "${SERVER_BIN}" ]] || die "server binary not found: ${SERVER_BIN}"
[[ -f "${AGENT_BIN}"  ]] || die "agent binary not found: ${AGENT_BIN}"
[[ -f "${OPENAI_CLIENT}" ]] || die "OpenAI SDK runner not found: ${OPENAI_CLIENT}"

MODEL_LABEL="${MODEL_PATH##*/}"
[[ -z "${MODEL_LABEL}" ]] && MODEL_LABEL="mock"

log "==========================================="
log "InferLoop Benchmark"
log "hardware : ${HARDWARE}"
log "backend  : ${BACKEND}"
log "model    : ${MODEL_LABEL}"
log "prompt   : ${PROMPT_MEAN} tokens"
log "output   : ${MAX_NEW_TOKENS} tokens"
log "levels   : ${LEVELS}"
log "==========================================="

echo ""
echo "<!-- paste the rows below into benchmarks/RESULTS.md -->"
echo ""
echo "| hardware | backend | conc | TTFT P50 (μs) | E2E P50 (μs) | tok/s | recv/sent | date |"
echo "|---|---|---:|---:|---:|---:|---:|---|"

for N in ${LEVELS}; do
    run_one_level "${N}"
done

echo ""
log "Done. Copy the rows above into benchmarks/RESULTS.md and open a PR!"
