#!/usr/bin/env sh
# llama.cpp strict comparison runner.
#
# Prerequisites (external, not shipped):
#   - llama-server built from llama.cpp
#   - GGUF converted from the SAME frozen checkpoint used by InferLoop
#     (Qwen2.5-0.5B-Instruct, same revision/digest)
#
# Usage:
#   LLAMA_SERVER=/path/to/llama-server \
#   LLAMA_GGUF=/path/to/qwen2.5-0.5b-instruct.gguf \
#   ./run_llama_cpp.sh [--memory 4g] [--reverse-memory 768m]
#
# Output: result.json + metrics.txt in CWD.
set -eu

LLAMA_SERVER="${LLAMA_SERVER:-llama-server}"
LLAMA_GGUF="${LLAMA_GGUF:?set LLAMA_GGUF to the GGUF path}"
MEMORY="${MEMORY:-4g}"
REVERSE_MEMORY="${REVERSE_MEMORY:-768m}"
PORT="${PORT:-18080}"
PROMPT="${PROMPT:-The capital of France is}"
MAX_TOKENS="${MAX_TOKENS:-32}"

if ! command -v "$LLAMA_SERVER" >/dev/null 2>&1 && [ ! -x "$LLAMA_SERVER" ]; then
    echo "ERROR: llama-server not found ($LLAMA_SERVER)" >&2
    exit 2
fi

echo "NOT-EXECUTED: llama.cpp requires external llama-server + GGUF artifact."
echo "Run on the target machine with the same cgroup ceiling to fill result.json."
cat > result.json <<EOF
{
  "engine": "llama.cpp",
  "startup": "NOT-EXECUTED",
  "oom_events": "NOT-EXECUTED",
  "reverse_oom": "NOT-EXECUTED",
  "ttft_ms": null,
  "tokens_per_sec": null,
  "exit_code": null,
  "note": "requires llama-server + GGUF from same frozen checkpoint; see docs/comparison_methodology.md"
}
EOF
cat > metrics.txt <<EOF
engine=llama.cpp
status=NOT-EXECUTED
EOF
echo "wrote result.json (NOT-EXECUTED)"
