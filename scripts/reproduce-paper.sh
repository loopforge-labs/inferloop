#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

# shellcheck disable=SC1091
source "${SCRIPT_DIR}/_load_experiment_env.sh"

TOPOLOGY="${INFERLOOP_TOPOLOGY:-two-node}"
SERVER_HOST="${GPU_PUBLIC_HOST_1:?GPU_PUBLIC_HOST_1 is required}"
SERVER_PRIVATE_IP="${GPU1_PRIVATE_IP:?GPU1_PRIVATE_IP is required}"
BACKEND="${INFERLOOP_BACKEND:-trt}"
MODEL_PATH="${INFERLOOP_MODEL_PATH:-${TRTLLM_ENGINE_DIR:-}}"
OUT_DIR="${OUT_DIR:-${REPO_ROOT}/out/experiments/paper-$(date +%Y%m%d-%H%M%S)}"

if [[ -z "${MODEL_PATH}" ]]; then
    echo "INFERLOOP_MODEL_PATH or TRTLLM_ENGINE_DIR must be set in the experiment env." >&2
    exit 1
fi

args=(
    "${REPO_ROOT}/experiments/orchestrators/run_aliyun_inferloop_sweep.py"
    --ssh-key "${SSH_KEY:?SSH_KEY is required}"
    --ssh-user "${SSH_USER:-ubuntu}"
    --server-host "${SERVER_HOST}"
    --server-private-ip "${SERVER_PRIVATE_IP}"
    --server-work-root "${REMOTE_WORK_ROOT:-/home/${SSH_USER:-ubuntu}/inferloop/out-inferloop-run}"
    --agent-work-root "${REMOTE_WORK_ROOT:-/home/${SSH_USER:-ubuntu}/inferloop/out-inferloop-run}"
    --server-build-root "${REMOTE_BUILD_ROOT:-/home/${SSH_USER:-ubuntu}/inferloop/out/linux-cloud}"
    --backend "${BACKEND}"
    --model-path "${MODEL_PATH}"
    --rates "${INFERLOOP_RATES:-5,10,15,20}"
    --requests-per-rate "${INFERLOOP_REQUESTS_PER_RATE:-60}"
    --max-new-tokens "${INFERLOOP_MAX_NEW_TOKENS:-128}"
    --prompt-mean "${INFERLOOP_PROMPT_MEAN:-256}"
    --prompt-stddev "${INFERLOOP_PROMPT_STDDEV:-128}"
    --out-dir "${OUT_DIR}"
)

if [[ "${TOPOLOGY}" != "single" && -z "${CPU_PUBLIC_HOST:-}" ]]; then
    echo "CPU_PUBLIC_HOST is required for two-node paper reproduction." >&2
    exit 1
fi

if [[ "${TOPOLOGY}" != "single" && -n "${CPU_PUBLIC_HOST:-}" ]]; then
    args+=(--agent-host "${CPU_PUBLIC_HOST}" --agent-build-root "${REMOTE_AGENT_BUILD_ROOT:-${REMOTE_BUILD_ROOT:-/home/${SSH_USER:-ubuntu}/inferloop/out/linux-cloud}}")
fi

if [[ -n "${GPU_PUBLIC_HOST_2:-}" && -n "${GPU2_PRIVATE_IP:-}" ]]; then
    args+=(--server-host-2 "${GPU_PUBLIC_HOST_2}" --server-private-ip-2 "${GPU2_PRIVATE_IP}")
fi

append_if_set() {
    local flag="$1"
    local value="$2"
    if [[ -n "${value}" ]]; then
        args+=("${flag}" "${value}")
    fi
}

append_if_set --trt-num-layers "${TRT_NUM_LAYERS:-}"
append_if_set --trt-num-kv-heads "${TRT_NUM_KV_HEADS:-}"
append_if_set --trt-head-dim "${TRT_HEAD_DIM:-}"
append_if_set --trt-vocab-size "${TRT_VOCAB_SIZE:-}"
append_if_set --trt-tokens-per-block "${TRT_TOKENS_PER_BLOCK:-}"
append_if_set --trt-kv-elem-bytes "${TRT_KV_ELEM_BYTES:-}"
append_if_set --trt-max-tokens "${TRT_MAX_TOKENS:-}"
append_if_set --trt-eog-token "${TRT_EOG_TOKEN:-}"

exec python3 "${args[@]}" "$@"
