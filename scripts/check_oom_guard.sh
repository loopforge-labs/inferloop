#!/bin/sh
# Reverse OOM guard: must be run under an intentionally insufficient cgroup
# limit. Expected: controlled non-zero GTest failure with
# 'CPU cold-load memory admission rejected', never exit 137.
set -eu

MODEL="${INFERLOOP_QWEN05B_MODEL:-/opt/inferloop-edge-runtime/models/qwen}"
if [ ! -f "$MODEL/model.safetensors" ] && [ ! -f "$MODEL" ]; then
    echo "model not found: $MODEL" >&2
    exit 2
fi

echo "This command must be started with an intentionally insufficient cgroup limit."
echo "Expected result: a controlled non-zero GTest failure with"
echo "'CPU cold-load memory admission rejected', never exit 137."

set +e
/opt/inferloop-edge-runtime/test_llm_gpu_serving_qwen2_cpu
status=$?
set -e
if [ "$status" -eq 137 ]; then
    echo "FAIL: kernel OOM kill detected" >&2
    exit 1
fi
echo "controlled status=$status"
