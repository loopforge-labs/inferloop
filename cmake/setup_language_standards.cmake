# ============================================================================
# Language Standards Configuration
# ============================================================================
# Modern C/C++ language standard setup leveraging CMake 4.1's enhanced
# compiler feature detection and validation.
#
# Defaults:
#   - C17 baseline (system compatibility)
#   - C++23 baseline (modern features, C++20 minimum)
#
# Layering:
#   This script is the *mechanism* layer. Its job is to validate the requested
#   standard, expose the matching compile-feature, and install a single safety
#   default (STANDARD_REQUIRED=ON) so an unsupported compiler fails loudly.
#
#   The *policy* layer is CMakePresets.json (and toolchain files). Choices that
#   vary legitimately per platform / build profile - notably CMAKE_C_EXTENSIONS
#   and CMAKE_CXX_EXTENSIONS (GNU vs strict ISO) - are deliberately NOT set
#   here. Each preset declares its own stance, and unset means "let the
#   toolchain decide".
#
# Features:
#   - Project-scoped standard selection via cache variables
#   - Overridable through CMAKE_C_STANDARD / CMAKE_CXX_STANDARD (preset, toolchain, -D)
#   - Strict-standard enforcement (STANDARD_REQUIRED=ON) as a non-policy safety
#     default; still overridable by the caller via the same mechanisms
#   - Enhanced compiler feature validation
#   - Future-ready for C++26/C23 adoption
#   - Automatic compile feature mapping (c_std_17, cxx_std_23, etc.)
#
# Supported Standards:
#   - C: C11, C17, C23
#   - C++: C++20, C++23, C++26

include_guard(GLOBAL)

# ============================================================================
# Main Function
# ============================================================================

# ----------------------------------------------------------------------------
# project_setup_language_standards
# ----------------------------------------------------------------------------
# Configures C and C++ language standards with validation and feature mapping.
#
# This function:
#   1. Sets default language standards (C17, C++23)
#   2. Validates selected standards against supported list
#   3. Maps standards to CMake compile features
#   4. Exports PROJECT_C_FEATURE and PROJECT_CXX_FEATURE variables
#   5. Configures CMake GUI dropdowns (STRINGS property)
#   6. Disables C++20 modules scanning by default
#
# Must Be Called:
#   - By project_setup_global_options()
#   - Before any targets are created
#
# Usage:
#   project_setup_language_standards()
#   # Now CMAKE_C_STANDARD=17, CMAKE_CXX_STANDARD=23
#   # PROJECT_C_FEATURE=c_std_17, PROJECT_CXX_FEATURE=cxx_std_23
#
# Overriding Defaults:
#   # In CMakePresets.json:
#   "cacheVariables": {
#     "CMAKE_CXX_STANDARD": "20"
#   }
#   
#   # Or via command line:
#   cmake -DCMAKE_CXX_STANDARD=20 ..
#
# Created Variables:
#   - CMAKE_C_STANDARD     - C language standard (CACHE STRING)
#   - CMAKE_CXX_STANDARD   - C++ language standard (CACHE STRING)
#   - PROJECT_C_FEATURE    - C compile feature (CACHE INTERNAL)
#   - PROJECT_CXX_FEATURE  - C++ compile feature (CACHE INTERNAL)
#
function(project_setup_language_standards)
    # ========================================================================
    # C Language Standard
    # ========================================================================
    # Default: C17 for system compatibility.
    #
    # Policy boundary: this script is the *mechanism* layer - it validates the
    # requested standard, exposes the compile-feature, and installs a single
    # safety default (STANDARD_REQUIRED=ON) so an unsupported compiler fails
    # loudly instead of silently falling back. The *policy* knobs that vary
    # legitimately per platform - especially CMAKE_C_EXTENSIONS (GNU vs
    # strict-ISO) - belong in CMakePresets.json / toolchain files, not here.
    block()
        set(_supported_c_standards 11 17 23)

        set(CMAKE_C_STANDARD 17 CACHE STRING "C language standard (default: C17)")

        if(NOT CMAKE_C_STANDARD IN_LIST _supported_c_standards)
            list(JOIN _supported_c_standards ", " _supp_c_str)
            message(FATAL_ERROR
                "C standard C${CMAKE_C_STANDARD} not supported.\n"
                "Supported standards: ${_supp_c_str}")
        endif()

        # Safety default (no FORCE): make standard mismatch a hard error
        # instead of a silent downgrade. Caller can still flip to OFF via
        # preset / -D if a permissive build is genuinely wanted.
        set(CMAKE_C_STANDARD_REQUIRED ON CACHE BOOL "Require selected C standard (no silent fallback)")

        set_property(CACHE CMAKE_C_STANDARD PROPERTY STRINGS ${_supported_c_standards})

        # CMake compile-feature naming is mechanical (c_std_NN); avoid the
        # parallel if/elseif chain and let the validated standard number drive
        # the feature directly.
        set(PROJECT_C_FEATURE "c_std_${CMAKE_C_STANDARD}" CACHE INTERNAL
            "Compile feature enforcing selected C standard")
    endblock()

    # ========================================================================
    # C++ Language Standard
    # ========================================================================
    # Default: C++23 for modern features. Mirrors the C branch above: validate,
    # expose the compile-feature, install STANDARD_REQUIRED=ON as the only
    # safety default. CMAKE_CXX_EXTENSIONS stays a preset-level policy knob.
    block()
        set(_supported_cxx_standards 20 23 26)

        set(CMAKE_CXX_STANDARD 23 CACHE STRING "C++ standard (default: C++23)")

        if(NOT CMAKE_CXX_STANDARD IN_LIST _supported_cxx_standards)
            list(JOIN _supported_cxx_standards ", " _supp_cxx_str)
            message(FATAL_ERROR
                "C++ standard C++${CMAKE_CXX_STANDARD} not supported.\n"
                "Supported standards: ${_supp_cxx_str}")
        endif()

        # Safety default only; see CMAKE_C_STANDARD_REQUIRED note above.
        # CMAKE_CXX_EXTENSIONS is intentionally NOT set here - GNU-vs-ISO is
        # a per-platform policy choice and lives in CMakePresets.json.
        set(CMAKE_CXX_STANDARD_REQUIRED ON CACHE BOOL "Require selected C++ standard (no silent fallback)")

        set_property(CACHE CMAKE_CXX_STANDARD PROPERTY STRINGS ${_supported_cxx_standards})

        # cxx_std_NN naming is mechanical - skip the parallel if/elseif chain.
        set(PROJECT_CXX_FEATURE "cxx_std_${CMAKE_CXX_STANDARD}" CACHE INTERNAL
            "Compile feature enforcing selected C++ standard")
    endblock()

    # ========================================================================
    # Additional Configuration
    # ========================================================================

    # Disable C++20 modules scanning by default (opt-in per-target).
    # No FORCE: a preset / toolchain / -D override that explicitly turns this
    # on should not be silently undone by the base configuration layer.
    set(CMAKE_CXX_SCAN_FOR_MODULES OFF CACHE BOOL
        "Disable C++20 modules scanning globally")

    # ========================================================================
    # Observability
    # ========================================================================
    message(STATUS "Language standards: C${CMAKE_C_STANDARD}, C++${CMAKE_CXX_STANDARD}")
endfunction()
