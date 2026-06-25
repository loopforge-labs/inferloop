#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export INFERLOOP_TOPOLOGY=two-node
exec bash "${SCRIPT_DIR}/reproduce-paper.sh" "$@"
