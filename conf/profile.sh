#!/usr/bin/env bash
umask 022

_profile_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [[ -f "${_profile_dir}/../profile/profile.sh" ]]; then
    # shellcheck disable=SC1090
    source "${_profile_dir}/../profile/profile.sh"
fi

export INFERLOOP_ROOT="$(cd "${_profile_dir}/.." && pwd)"

_run_inferloop_script() {
    local script_path="$1"
    shift
    bash "${INFERLOOP_ROOT}/${script_path}" "$@"
}

inferloop_build() {
    bash "${INFERLOOP_ROOT}/mk.sh" "$@"
}

inferloop_smoke() {
    _run_inferloop_script "scripts/smoke.sh" "$@"
}

inferloop_deploy_single() {
    _run_inferloop_script "scripts/deploy-single-node.sh" "$@"
}

inferloop_deploy_two() {
    _run_inferloop_script "scripts/deploy-two-node.sh" "$@"
}

inferloop_reproduce() {
    _run_inferloop_script "scripts/reproduce-paper.sh" "$@"
}

inferloop_env_check() {
    echo "=== InferLoop Environment Check ==="
    echo "INFERLOOP_ROOT: ${INFERLOOP_ROOT}"
    echo "WORK_ROOT: ${WORK_ROOT:-unset}"
    echo "build entry: $([ -x "${INFERLOOP_ROOT}/mk.sh" ] && echo OK || echo MISSING)"
    echo "smoke entry: $([ -x "${INFERLOOP_ROOT}/scripts/smoke.sh" ] && echo OK || echo MISSING)"
    echo "paper entry: $([ -x "${INFERLOOP_ROOT}/scripts/reproduce-paper.sh" ] && echo OK || echo MISSING)"
    if [[ -f "${INFERLOOP_ROOT}/.env" ]]; then
        echo "experiment env: ${INFERLOOP_ROOT}/.env"
    elif [[ -f "${INFERLOOP_ROOT}/configs/experiment.env.local" ]]; then
        echo "experiment env: ${INFERLOOP_ROOT}/configs/experiment.env.local"
    else
        echo "experiment env: missing (.env or configs/experiment.env.local)"
    fi
}

alias il-build='inferloop_build'
alias il-smoke='inferloop_smoke'
alias il-deploy-single='inferloop_deploy_single'
alias il-deploy-two='inferloop_deploy_two'
alias il-paper='inferloop_reproduce'
alias il-env-check='inferloop_env_check'
