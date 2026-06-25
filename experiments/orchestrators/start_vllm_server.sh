#!/usr/bin/env bash
set -euo pipefail

: "${VLLM_MODEL:?VLLM_MODEL is required}"
: "${VLLM_TOKENIZER:?VLLM_TOKENIZER is required}"
: "${VLLM_PORT:?VLLM_PORT is required}"

VLLM_GPU_MEMORY_UTILIZATION="${VLLM_GPU_MEMORY_UTILIZATION:-0.90}"
VLLM_MAX_MODEL_LEN="${VLLM_MAX_MODEL_LEN:-4096}"
VLLM_EXTRA_ARGS="${VLLM_EXTRA_ARGS:-}"

if [[ -n "${WORK_ROOT:-}" ]]; then
    cd "${WORK_ROOT}"
fi

extra_args=()
if [[ -n "${VLLM_EXTRA_ARGS}" ]]; then
    # shellcheck disable=SC2206
    extra_args=(${VLLM_EXTRA_ARGS})
fi

exec python3 -m vllm.entrypoints.openai.api_server     --model "${VLLM_MODEL}"     --tokenizer "${VLLM_TOKENIZER}"     --host 0.0.0.0     --port "${VLLM_PORT}"     --gpu-memory-utilization "${VLLM_GPU_MEMORY_UTILIZATION}"     --max-model-len "${VLLM_MAX_MODEL_LEN}"     "${extra_args[@]}"
