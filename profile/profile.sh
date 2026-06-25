#!/usr/bin/env bash

[ -n "${DEV_ENV_LOADED:-}" ] && return 0 2>/dev/null || true
export DEV_ENV_LOADED=1

_profile_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export INFERLOOP_ROOT="$(cd "${_profile_dir}/.." && pwd)"

# Single source of truth for build/install output
export WORK_ROOT="$HOME/work"

# vcpkg configuration
export VCPKG_ROOT="${VCPKG_ROOT:-$HOME/vcpkg}"
export VCPKG_FEATURE_FLAGS="manifests,binarycaching"
export VCPKG_DEFAULT_BINARY_CACHE="${VCPKG_DEFAULT_BINARY_CACHE:-$HOME/.cache/vcpkg}"
export VCPKG_DEFAULT_TRIPLET="${VCPKG_DEFAULT_TRIPLET:-x64-linux}"

# Force system compilers
export CC="/usr/bin/gcc"
export CXX="/usr/bin/g++"
export AR="/usr/bin/ar"
export RANLIB="/usr/bin/ranlib"
export VCPKG_KEEP_ENV_VARS="CC;CXX;AR;RANLIB"

# Ensure dirs
mkdir -p "${WORK_ROOT}" "${WORK_ROOT}/bin" "${WORK_ROOT}/lib" "${VCPKG_DEFAULT_BINARY_CACHE}"

# Runtime search path: append $WORK_ROOT/lib to LD_LIBRARY_PATH (one-liner)
export PATH="${WORK_ROOT}/bin${PATH:+:${PATH}}"
export LD_LIBRARY_PATH="${WORK_ROOT}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
