#!/usr/bin/env sh
# TRT-LLM strict comparison runner (CUDA target device required).
#
# Prerequisites (external, not shipped):
#   - NVIDIA GPU host with TensorRT-LLM installed
#   - Engine built from the same frozen Qwen2.5-0.5B-Instruct checkpoint
#
# Usage:
#   ./run_trtllm.sh [--memory 4g] [--reverse-memory 768m]
#
# Output: result.json + metrics.txt in CWD.
set -eu

MEMORY="${MEMORY:-4g}"
REVERSE_MEMORY="${REVERSE_MEMORY:-768m}"
ENGINE_DIR="${ENGINE_DIR:?set ENGINE_DIR to the TRT-LLM engine directory}"
PROMPT="${PROMPT:-The capital of France is}"
MAX_TOKENS="${MAX_TOKENS:-32}"

echo "NOT-EXECUTED: TRT-LLM requires a CUDA target device; this CPU artifact has none."
echo "Run on the GPU target with the same cgroup ceiling to fill result.json."
cat > result.json <<EOF
{
  "engine": "TRT-LLM",
  "startup": "NOT-EXECUTED",
  "oom_events": "NOT-EXECUTED",
  "reverse_oom": "NOT-EXECUTED",
  "ttft_ms": null,
  "tokens_per_sec": null,
  "exit_code": null,
  "note": "requires CUDA target + TensorRT-LLM engine; see docs/comparison_methodology.md"
}
EOF
cat > metrics.txt <<EOF
engine=trtllm
status=NOT-EXECUTED
EOF
echo "wrote result.json (NOT-EXECUTED)"
