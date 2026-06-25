#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

DEFAULT_ENV="${REPO_ROOT}/.env"
LOCAL_CONFIG_ENV="${REPO_ROOT}/configs/experiment.env.local"
ENV_FILE="${INFERLOOP_ENV_FILE:-}"

if [[ -z "${ENV_FILE}" ]]; then
    if [[ -f "${DEFAULT_ENV}" ]]; then
        ENV_FILE="${DEFAULT_ENV}"
    elif [[ -f "${LOCAL_CONFIG_ENV}" ]]; then
        ENV_FILE="${LOCAL_CONFIG_ENV}"
    fi
fi

if [[ -z "${ENV_FILE}" || ! -f "${ENV_FILE}" ]]; then
    cat >&2 <<'EOF'
Missing experiment environment file.
Copy configs/experiment.env.example to .env or configs/experiment.env.local, then fill in your hosts, SSH key, and model paths.
EOF
    exit 1
fi

# shellcheck disable=SC1090
source "${ENV_FILE}"
