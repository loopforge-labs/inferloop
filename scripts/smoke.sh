#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
PROFILE_SCRIPT="${REPO_ROOT}/profile/profile.sh"

if [[ -f "${PROFILE_SCRIPT}" ]]; then
    # shellcheck disable=SC1090
    source "${PROFILE_SCRIPT}"
fi

export INSTALL_ROOT="${INSTALL_ROOT:-${WORK_ROOT}}"
export INFERLOOP_RUNTIME_ROOT="${INFERLOOP_RUNTIME_ROOT:-${WORK_ROOT}/smoke}"

SMOKE_VENV="${INFERLOOP_SMOKE_VENV:-${INFERLOOP_RUNTIME_ROOT}/.venv}"
if ! python3 - <<'PY' >/dev/null 2>&1
import openai
PY
then
    python3 -m venv "${SMOKE_VENV}"
    "${SMOKE_VENV}/bin/python" -m pip install --upgrade pip >/dev/null
    "${SMOKE_VENV}/bin/python" -m pip install openai >/dev/null
    export OPENAI_CLIENT_PYTHON="${SMOKE_VENV}/bin/python"
else
    export OPENAI_CLIENT_PYTHON="${OPENAI_CLIENT_PYTHON:-python3}"
fi

exec bash "${REPO_ROOT}/experiments/helpers/run_local_mock_scheduler.sh" "$@"
