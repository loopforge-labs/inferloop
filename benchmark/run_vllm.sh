#!/usr/bin/env sh
# vLLM strict comparison runner (CUDA target device required).
#
# Prerequisites (external, not shipped):
#   - NVIDIA GPU host with vLLM installed
#   - Same frozen Qwen2.5-0.5B-Instruct checkpoint
#
# Usage:
#   ./run_vllm.sh [--memory 4g] [--reverse-memory 768m]
#
# Output: result.json + metrics.txt in CWD.
set -eu

MEMORY="${MEMORY:-4g}"
REVERSE_MEMORY="${REVERSE_MEMORY:-768m}"
MODEL="${MODEL:?set MODEL to the frozen checkpoint path}"
PROMPT="${PROMPT:-The capital of France is}"
MAX_TOKENS="${MAX_TOKENS:-32}"

echo "NOT-EXECUTED: vLLM requires a CUDA target device; this CPU artifact has none."
echo "Run on the GPU target with the same cgroup ceiling to fill result.json."
cat > result.json <<EOF
{
  "engine": "vLLM",
  "startup": "NOT-EXECUTED",
  "oom_events": "NOT-EXECUTED",
  "reverse_oom": "NOT-EXECUTED",
  "ttft_ms": null,
  "tokens_per_sec": null,
  "exit_code": null,
  "note": "requires CUDA target + vLLM; see docs/comparison_methodology.md"
}
EOF
cat > metrics.txt <<EOF
engine=vllm
status=NOT-EXECUTED
EOF
echo "wrote result.json (NOT-EXECUTED)"
