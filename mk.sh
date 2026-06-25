#!/usr/bin/env bash
# -*- coding: utf-8 -*-
#
# Unified build driver (Pure Shell)

set -euo pipefail

# -----------------------------
# Global Variables
# -----------------------------

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT_ROOT="${PROJECT_ROOT}/out"
OUT_DIR="${OUT_ROOT}"
PROFILE_SCRIPT="${PROJECT_ROOT}/profile/profile.sh"

if [[ -f "${PROFILE_SCRIPT}" ]]; then
    # shellcheck disable=SC1090
    source "${PROFILE_SCRIPT}"
fi

# Color output
if [[ -t 1 ]]; then
    RED='\033[0;31m'
    GREEN='\033[0;32m'
    YELLOW='\033[1;33m'
    NC='\033[0m'
else
    RED='' GREEN='' YELLOW='' NC=''
fi

# -----------------------------
# Utilities
# -----------------------------

eprint() {
    echo -e "${RED}$*${NC}" >&2
}

info() {
    echo -e "${GREEN}[mk.sh]${NC} $*"
}

warn() {
    echo -e "${YELLOW}[mk.sh]${NC} $*"
}

cpu_jobs() {
    if command -v nproc &>/dev/null; then
        nproc
    elif [[ -f /proc/cpuinfo ]]; then
        grep -c ^processor /proc/cpuinfo
    else
        echo "4"
    fi
}

ensure_dir() {
    mkdir -p "$1"
}

ensure_vcpkg_cache() {
    local cache="${VCPKG_DEFAULT_BINARY_CACHE:-${HOME}/.cache/vcpkg}"
    ensure_dir "$cache"
    echo "$cache"
}

preset_exists() {
    local cfg_preset="$1"
    local preset_file
    while IFS= read -r preset_file; do
        if grep -Eq "\"name\"[[:space:]]*:[[:space:]]*\"${cfg_preset}\"" "$preset_file"; then
            return 0
        fi
    done < <(find "${PROJECT_ROOT}/cmake/presets" "${PROJECT_ROOT}/src" -type f \( -name "CMakePresets.json" -o -name "*.json" \) 2>/dev/null)

    grep -Eq "\"name\"[[:space:]]*:[[:space:]]*\"${cfg_preset}\"" "${PROJECT_ROOT}/CMakePresets.json"
}

default_preset() {
    echo "linux-release"
}

build_dir_for_preset() {
    local cfg_preset="$1"
    echo "${OUT_ROOT}/${cfg_preset}"
}

# -----------------------------
# ccache detection
# -----------------------------

detect_ccache() {
    if [[ "${DISABLE_CCACHE:-}" =~ ^(1|ON|TRUE|YES)$ ]]; then
        return 1
    fi
    command -v ccache &>/dev/null
}

# -----------------------------
# vcpkg management
# -----------------------------

ensure_vcpkg() {
    if [[ -f "${VCPKG_ROOT}/vcpkg" || -f "${VCPKG_ROOT}/vcpkg.exe" ]]; then
        return 0
    fi

    info "vcpkg not found at ${VCPKG_ROOT}. Starting automatic installation..."
    
    # Check if git is installed
    if ! command -v git &>/dev/null; then
        eprint "Error: git is required to clone vcpkg but was not found in PATH."
        return 1
    fi

    # If VCPKG_ROOT exists but doesn't contain vcpkg, let's check if we can clone into it
    if [[ -d "${VCPKG_ROOT}" ]]; then
        if [[ -f "${VCPKG_ROOT}/bootstrap-vcpkg.sh" ]]; then
            info "vcpkg directory exists and contains bootstrap-vcpkg.sh. Bootstrapping..."
        else
            warn "Directory ${VCPKG_ROOT} exists but is incomplete. Removing and re-cloning..."
            rm -rf "${VCPKG_ROOT}"
        fi
    fi

    if [[ ! -d "${VCPKG_ROOT}" ]]; then
        local parent_dir
        parent_dir=$(dirname "${VCPKG_ROOT}")
        ensure_dir "${parent_dir}"

        info "Cloning vcpkg into ${VCPKG_ROOT}..."
        if ! git clone https://github.com/microsoft/vcpkg.git "${VCPKG_ROOT}"; then
            eprint "Error: Failed to clone vcpkg repository."
            return 1
        fi
    fi

    info "Bootstrapping vcpkg..."
    local bootstrap_script="${VCPKG_ROOT}/bootstrap-vcpkg.sh"
    if [[ ! -f "${bootstrap_script}" ]]; then
        eprint "Error: bootstrap-vcpkg.sh not found in ${VCPKG_ROOT}."
        return 1
    fi

    if ! bash "${bootstrap_script}" -disableMetrics; then
        eprint "Error: Failed to bootstrap vcpkg."
        return 1
    fi

    info "vcpkg installed and bootstrapped successfully at ${VCPKG_ROOT}."
}

clean_vcpkg_all() {
    local build_dir="${1:-}"
    local cache_dir
    cache_dir=$(ensure_vcpkg_cache)
    
    if [[ -d "$cache_dir" ]]; then
        info "Cleaning vcpkg binary cache: $cache_dir"
        rm -rf "$cache_dir"
        ensure_dir "$cache_dir"
    fi
    
    if [[ -n "${VCPKG_ROOT:-}" ]]; then
        for sub in installed buildtrees packages downloads; do
            local p="${VCPKG_ROOT}/${sub}"
            if [[ -d "$p" ]]; then
                info "Cleaning vcpkg ${sub}: $p"
                rm -rf "$p"
            fi
        done
    fi
    
    # Local vcpkg_installed
    local -a local_paths=()
    if [[ -n "$build_dir" ]]; then
        local_paths+=("${build_dir}/vcpkg_installed")
    fi
    if [[ -n "${WORK_ROOT:-}" ]]; then
        local_paths+=("${WORK_ROOT}/build/vcpkg_installed")
    fi
    for p in "${local_paths[@]}"; do
        if [[ -n "$p" && -d "$p" ]]; then
            info "Cleaning local vcpkg_installed: $p"
            rm -rf "$p"
        fi
    done
}

# -----------------------------
# Build functions
# -----------------------------

run_configure() {
    local cfg_preset="$1"
    
    ensure_dir "$OUT_DIR"
    info "Configuring... preset=${cfg_preset}"
    
    local cache_dir
    cache_dir=$(ensure_vcpkg_cache)
    
    export VCPKG_DEFAULT_BINARY_CACHE="$cache_dir"
    
    local cmd=(
        cmake
        -S "$PROJECT_ROOT"
        -B "$OUT_DIR"
        --preset "$cfg_preset"
        -Wno-dev
        --log-level=STATUS
    )

    if [[ -n "${CMAKE_ARGS:-}" ]]; then
        local -a extra_cmake_args=()
        # shellcheck disable=SC2206
        extra_cmake_args=(${CMAKE_ARGS})
        info "Appending CMAKE_ARGS: ${CMAKE_ARGS}"
        cmd+=("${extra_cmake_args[@]}")
    fi
    
    # Auto-detect and enable ccache if available
    if detect_ccache; then
        info "Enabling ccache for C and C++ compilers"
        cmd+=(
            "-DCMAKE_C_COMPILER_LAUNCHER=ccache"
            "-DCMAKE_CXX_COMPILER_LAUNCHER=ccache"
        )
    fi
    
    if ! "${cmd[@]}"; then
        warn "Retrying cmake configure with verbose logging..."
        cmd=(
            cmake
            -S "$PROJECT_ROOT"
            -B "$OUT_DIR"
            --preset "$cfg_preset"
            --log-level=VERBOSE
        )
        if [[ -n "${CMAKE_ARGS:-}" ]]; then
            local -a extra_cmake_args=()
            # shellcheck disable=SC2206
            extra_cmake_args=(${CMAKE_ARGS})
            cmd+=("${extra_cmake_args[@]}")
        fi
        if detect_ccache; then
            cmd+=(
                "-DCMAKE_C_COMPILER_LAUNCHER=ccache"
                "-DCMAKE_CXX_COMPILER_LAUNCHER=ccache"
            )
        fi
        "${cmd[@]}" || exit $?
    fi
    
    printf '%s\n' "$cfg_preset" > "${OUT_DIR}/.mk_preset_name"
    info "Configure OK."
}

# Read preset from CMakeCache.txt
read_preset_from_cache() {
    local preset_stamp="${OUT_DIR}/.mk_preset_name"
    local cache="${OUT_DIR}/CMakeCache.txt"
    if [[ -f "$preset_stamp" ]]; then
        cat "$preset_stamp"
        return 0
    fi
    if [[ -f "$cache" ]]; then
        grep "^CMAKE_PRESET_NAME:STRING=" "$cache" 2>/dev/null | cut -d= -f2 || echo ""
    else
        echo ""
    fi
}

# -----------------------------
# Main
# -----------------------------

usage() {
    cat <<EOF
Usage: $0 [OPTIONS]

Unified build driver (Pure Shell)

Options:
  -a              Full rebuild (reconfigure, preserves vcpkg_installed)
  -r              Use linux-release preset
  -d              Use linux-debug preset
  -n NODE_ID      Quick debug build (alias for -d; NODE_ID is informational)
  -p PRESET       Use specific configure preset
  -t              Run tests after build
  -k              Run packaging after build
  -c              Clean vcpkg caches (use with -a to force vcpkg reinstall)
  -h              Show this help message

Environment variables:
  WORK_ROOT                    Installation prefix (required)
  VCPKG_ROOT                   vcpkg installation directory (required)
  DISABLE_CCACHE               Disable ccache detection (optional)

Examples:
  $0 -d                        # Incremental debug build
  $0 -n 1                      # Same as -d (debug build, node-1 hint)
  $0 -r                        # Incremental release build
  $0 -a -d                     # Full debug rebuild (preserves vcpkg_installed)
  $0 -a -c -d                  # Full rebuild + force vcpkg reinstall
  $0 -d -t                     # Debug build + run tests
  $0 -c                        # Clean vcpkg caches only (no build)
EOF
}

main() {
    local full_rebuild=false
    local use_release=false
    local use_debug=false
    local preset=""
    local run_tests=false
    local run_package=false
    local clean_vcpkg_cache=false
    
    # Parse arguments
    while getopts "ardp:tkch" opt; do
        case $opt in
            a) full_rebuild=true ;;
            r) use_release=true ;;
            d) use_debug=true ;;
            n) use_debug=true ;;   # -n NODE_ID: treat as debug build (NODE_ID is informational)
            p) preset="$OPTARG" ;;
            t) run_tests=true ;;
            k) run_package=true ;;
            c) clean_vcpkg_cache=true ;;
            h) usage; exit 0 ;;
            *) usage; exit 1 ;;
        esac
    done
    
    # Choose preset
    local selected_modes=0
    $use_release && ((selected_modes+=1))
    $use_debug && ((selected_modes+=1))
    if (( selected_modes > 1 )); then
        eprint "Error: -r and -d are mutually exclusive."
        return 1
    fi

    local cfg
    if [[ -n "$preset" ]]; then
        cfg="$preset"
    elif $use_debug; then
        cfg="linux-debug"
    elif $use_release; then
        cfg="linux-release"
    else
        # Default to the stable public release preset.
        cfg=$(default_preset)
    fi
    local requested_cfg="$cfg"
    OUT_DIR=$(build_dir_for_preset "$cfg")

    if ! preset_exists "$cfg"; then
        eprint "Error: preset '${cfg}' is not defined in the current preset set."
        return 1
    fi

    # Handle vcpkg cache cleaning
    if $clean_vcpkg_cache && ! $full_rebuild; then
        clean_vcpkg_all "$OUT_DIR"
        return 0
    fi
    
    # Environment checks
    if [[ -z "${WORK_ROOT:-}" ]]; then
        eprint "Error: WORK_ROOT is not set."
        return 1
    fi
    
    if [[ -z "${VCPKG_ROOT:-}" ]]; then
        eprint "Error: VCPKG_ROOT is not set."
        return 1
    fi
    
    if [[ ! -d "$WORK_ROOT" ]]; then
        eprint "Error: WORK_ROOT does not exist: $WORK_ROOT"
        return 1
    fi
    
    if ! ensure_vcpkg; then
        eprint "Error: Failed to set up vcpkg."
        return 1
    fi
    
    local jobs
    jobs=$(cpu_jobs)
    
    # Full rebuild
    if $full_rebuild; then
        info "Full rebuild: ${OUT_DIR}"
        
        # 保护 vcpkg_installed 目录（严禁删除，重新编译耗时极长）
        local vcpkg_installed="${OUT_DIR}/vcpkg_installed"
        local vcpkg_backup="${OUT_ROOT}/.${cfg//\//_}.vcpkg_installed_backup_temp"
        
        if [[ -d "$vcpkg_installed" ]] && ! $clean_vcpkg_cache; then
            info "Protecting vcpkg_installed..."
            rm -rf "$vcpkg_backup" 2>/dev/null || true
            mv "$vcpkg_installed" "$vcpkg_backup"
        fi
        
        # 删除 out 目录（不包含 vcpkg_installed）
        if [[ -d "$OUT_DIR" ]]; then
            rm -rf "$OUT_DIR"
        fi
        ensure_dir "$OUT_DIR"
        
        # 恢复 vcpkg_installed
        if [[ -d "$vcpkg_backup" ]]; then
            info "Restoring vcpkg_installed..."
            mv "$vcpkg_backup" "$vcpkg_installed"
        fi
        
        if $clean_vcpkg_cache; then
            clean_vcpkg_all "$OUT_DIR"
        fi
        
        run_configure "$cfg"
        
        info "Building..."
        cmake --build "$OUT_DIR" -j "$jobs" || return $?
        
        info "Installing to WORK_ROOT..."
        cmake --install "$OUT_DIR" --prefix "$WORK_ROOT" || return $?
        
        if $run_tests; then
            info "Running tests..."
            ctest --test-dir "$OUT_DIR" -j "$jobs" || true
        fi
        
        if $run_package; then
            if [[ -f "${OUT_DIR}/CPackConfig.cmake" ]]; then
                info "Running packaging..."
                (cd "$OUT_DIR" && cpack) || true
            else
                warn "Warning: no CPackConfig.cmake. Skipping packaging."
            fi
        fi
        
        info "Full rebuild completed."
        return 0
    fi
    
    # Incremental build
    if [[ ! -f "${OUT_DIR}/CMakeCache.txt" ]]; then
        info "No configure found. Configuring with preset: ${cfg}"
        run_configure "$cfg"
    else
        # Read cached preset name
        local cached_preset
        cached_preset=$(read_preset_from_cache)
        if [[ -n "$cached_preset" && "$cached_preset" != "$requested_cfg" ]] && ( [[ -n "$preset" ]] || $use_release || $use_debug ); then
            warn "Existing configure uses preset '${cached_preset}', requested '${requested_cfg}' ignored. Use -a to reconfigure."
        elif [[ -z "$cached_preset" ]] && ( [[ -n "$preset" ]] || $use_release || $use_debug ); then
            warn "Existing configure found but preset name is unavailable; requested preset '${requested_cfg}' may not apply. Use -a to reconfigure."
        fi
        if [[ -n "$cached_preset" ]]; then
            cfg="$cached_preset"
        fi
    fi
    
    info "Building (incremental)..."
    cmake --build "$OUT_DIR" -j "$jobs" || return $?
    
    info "Installing to WORK_ROOT..."
    cmake --install "$OUT_DIR" --prefix "$WORK_ROOT" || return $?
    
    if $run_tests; then
        info "Running tests..."
        ctest --test-dir "$OUT_DIR" -j "$jobs" || true
    fi
    
    if $run_package; then
        if [[ -f "${OUT_DIR}/CPackConfig.cmake" ]]; then
            info "Running packaging..."
            (cd "$OUT_DIR" && cpack) || true
        else
            warn "Warning: no CPackConfig.cmake. Skipping packaging."
        fi
    fi
    
    info "Incremental build completed."
    return 0
}

# Run main function
main "$@"
