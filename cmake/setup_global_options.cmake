# ============================================================================
# Global Options Setup
# ============================================================================
# Central orchestrator for project-wide configuration.
#
# This module:
#   1. Validates timing (must run before any targets are created)
#   2. Sets up language standards (C/C++)
#   3. Auto-detects architecture (bitness, endianness)
#   4. Configures global CMake settings (PIC, RPATH, etc.)
#   5. Creates interface targets (project::defaults, preset::config, pal::*)
#   6. Creates preset targets
#
# Call Once: project_setup_global_options() in top-level CMakeLists.txt
#
# Dependencies:
#   - cmake/setup_language_standards.cmake
#   - cmake/define_imported_from_library.cmake
#   - cmake/define_preset_targets.cmake
#   - cmake/define_interface_targets.cmake

include_guard(GLOBAL)

# Core dependencies
include(${CMAKE_CURRENT_LIST_DIR}/setup_language_standards.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/define_imported_from_library.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/define_preset_targets.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/define_interface_targets.cmake)

# Target configuration modules (preload for subdirectories)
include(${CMAKE_CURRENT_LIST_DIR}/configure_target_executable.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/configure_target_shared.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/configure_target_module.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/configure_target_static.cmake)

# Dependency and utility modules (preload for subdirectories)
include(${CMAKE_CURRENT_LIST_DIR}/link_feature_dependencies.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/test_utils.cmake)

# ============================================================================
# Main Setup Function
# ============================================================================

# ----------------------------------------------------------------------------
# project_setup_global_options
# ----------------------------------------------------------------------------
# Initializes all project-wide global options and interface targets.
#
# This function orchestrates the entire global configuration process:
#   1. Validates no targets exist yet (timing check)
#   2. Configures IDE folder support (Visual Studio, Xcode)
#   3. Sets up language standards and policies
#   4. Registers and validates feature types
#   5. Auto-detects architecture (bitness, endianness)
#   6. Configures global CMake settings
#   7. Creates interface targets
#   8. Creates preset targets
#
# Must Be Called:
#   - Once, from top-level CMakeLists.txt
#   - BEFORE any add_library() or add_executable() calls
#
# Usage:
#   cmake_minimum_required(VERSION 3.25)
#   project(MyProject LANGUAGES C CXX)
#   
#   include(cmake/setup_global_options.cmake)
#   project_setup_global_options()  # ← Call here
#   
#   add_subdirectory(src)           # ← Now safe to add targets
#
# Created Targets:
#   - project::defaults   - Aggregate of all interface targets
#   - project::language   - C++ standard, exceptions, RTTI
#   - project::warnings   - Warning management
#   - project::hardening  - Security hardening + sanitizers
#   - project::platform   - Retained Linux runtime macros
#   - project::features   - Retained implementation macros
#   - pal::linux         - Retained Linux runtime system libraries
#   - preset::config      - CMakePresets.json options
#
# Auto-Detected Variables:
#   - TARGET_ARCH_BITS    - 32 or 64 (auto-detected from CMAKE_SIZEOF_VOID_P)
#   - TARGET_BIG_ENDIAN   - ON/OFF (auto-detected via TEST_BIG_ENDIAN)
#   - HAVE_FSTACK_CLASH_PROT - Compiler supports -fstack-clash-protection
#   - HAVE_FCF_PROT_FULL     - Compiler supports -fcf-protection=full
#   - HAVE_LD_RELRO_NOW      - Linker supports -Wl,-z,relro,-z,now
#
function(project_setup_global_options)
    # ========================================================================
    # Timing Validation
    # ========================================================================
    # CRITICAL: Must be called before any targets are created
    get_property(_existing_targets GLOBAL PROPERTY TARGETS)
    if(_existing_targets)
        message(FATAL_ERROR 
            "project_setup_global_options() must be called before any targets are created.\n"
            "Found existing targets: ${_existing_targets}")
    endif()

    # Contract: top-level CMakeLists.txt must publish PROJECT_CMAKE_DIR (the
    # project source root) into the cache BEFORE invoking this orchestrator -
    # see ./CMakeLists.txt where it is set via CMAKE_CURRENT_LIST_DIR + FORCE.
    # We deliberately do NOT fall back to CMAKE_CURRENT_SOURCE_DIR here: inside
    # a function that variable reflects the *caller's* directory, which is
    # only equal to the project root when invoked from the top-level file.
    # Silently picking it up would leak a hard-to-diagnose path bug into PCH
    # discovery and many BASE_DIRS references downstream.
    if(NOT DEFINED PROJECT_CMAKE_DIR)
        message(FATAL_ERROR
            "PROJECT_CMAKE_DIR is not defined. "
            "It must be set in the top-level CMakeLists.txt (before calling "
            "project_setup_global_options()) to the project source root, e.g.\n"
            "  set(PROJECT_CMAKE_DIR \"\${CMAKE_CURRENT_LIST_DIR}\" CACHE PATH \"Project root\" FORCE)")
    endif()

    # ========================================================================
    # IDE Configuration
    # ========================================================================
    if(CMAKE_GENERATOR MATCHES "Visual Studio|Xcode")
        set_property(GLOBAL PROPERTY USE_FOLDERS ON)
        set_property(GLOBAL PROPERTY PREDEFINED_TARGETS_FOLDER "CMakeTargets")
    endif()

    # ========================================================================
    # Language Standards & Policies
    # ========================================================================
    project_setup_language_standards()

    # ========================================================================
    # Auto-Detection: Architecture Bitness
    # ========================================================================
    if(NOT DEFINED TARGET_ARCH_BITS)
        block()
            if(CMAKE_SIZEOF_VOID_P EQUAL 8)
                set(_arch_bits 64)
            else()
                set(_arch_bits 32)
            endif()
            set(TARGET_ARCH_BITS ${_arch_bits} CACHE STRING 
                "Target architecture bitness (auto-detected)")
        endblock()
        set_property(CACHE TARGET_ARCH_BITS PROPERTY STRINGS 32 64)
    endif()

    # ========================================================================
    # Auto-Detection: Endianness
    # ========================================================================
    # Endianness is an architectural property of the target, not a policy knob.
    # Native build: probe via TEST_BIG_ENDIAN (runs a test binary on the host,
    #   which equals the target).
    # Cross build : probing is unreliable (test binary cannot execute on host);
    #   require the preset/toolchain file to declare TARGET_BIG_ENDIAN
    #   explicitly. Silently defaulting to little-endian is dangerous - the
    #   wrong value miscompiles every byte-order macro in the project, which
    #   corrupts wire protocols and on-disk layouts rather than just hurting
    #   performance.
    include(TestBigEndian)
    if(NOT DEFINED TARGET_BIG_ENDIAN)
        if(CMAKE_CROSSCOMPILING)
            message(FATAL_ERROR
                "Cross-compile build but TARGET_BIG_ENDIAN is not declared. "
                "Architectural properties must be set explicitly by the "
                "preset/toolchain - host probing would be unreliable.\n"
                "Set TARGET_BIG_ENDIAN to ON (big-endian, e.g. PowerPC BE, "
                "MIPS BE, SPARC) or OFF (little-endian, e.g. x86_64, AArch64, "
                "RISC-V) in CMakePresets.json or the toolchain file.")
        endif()
        TEST_BIG_ENDIAN(_is_big_endian)
        set(TARGET_BIG_ENDIAN ${_is_big_endian} CACHE BOOL
            "Target uses big-endian byte order (auto-detected, native build)")
    endif()

    # ========================================================================
    # Global CMake Settings
    # ========================================================================
    
    # Position-independent code (PIC/PIE)
    #
    # Libraries: CMake auto-adds -fPIC for SHARED/MODULE targets; we do NOT
    # set CMAKE_POSITION_INDEPENDENT_CODE globally so STATIC libs that are
    # only consumed by libraries (not executables) stay free of the cost.
    #
    # Executables: PIE is security policy (ASLR), not deterministic mechanism.
    # Hardened/server builds want it ON; embedded builds without ASLR or certain
    # sanitizer/runtime combos may want it OFF. Expose as a
    # preset-overridable knob; configure_target_executable.cmake consumes it
    # via POSITION_INDEPENDENT_CODE (CMake then emits -fPIE / -pie as the
    # toolchain dictates - no double-wiring with manual link options).
    set(PROJECT_EXECUTABLE_PIE ON CACHE BOOL
        "Build executables as Position-Independent Executables (ASLR)")

    # Package discovery preference
    set(CMAKE_FIND_PACKAGE_PREFER_CONFIG ON CACHE BOOL 
        "Prefer config packages over Find modules")

    # Retained Linux runtime: use relative RPATH entries where supported.
    set(CMAKE_BUILD_RPATH_USE_ORIGIN ON CACHE BOOL 
        "Use $ORIGIN in build RPATH")
    set(CMAKE_INSTALL_RPATH_USE_LINK_PATH ON CACHE BOOL 
        "Add library directories to install RPATH")
    set(CMAKE_BUILD_WITH_INSTALL_RPATH OFF CACHE BOOL 
        "Use install RPATH in build tree (OFF recommended for dev/test)")

    # ========================================================================
    # Compiler Frontend Classification (deterministic, derived from toolchain)
    # ========================================================================
    # PROJECT_HAS_MSVC_FRONTEND - true for native MSVC AND for clang-cl, i.e.
    #   "compiler accepts MSVC-style flags (/permissive-, /Zc:..., /bigobj, ...)".
    #   CMake's MSVC variable already covers both cases; use it as the canonical
    #   source of truth.
    # PROJECT_HAS_MSVC_NATIVE  - true only for native cl.exe; needed for the
    #   handful of flags clang-cl rejects (e.g. /MP).
    # PROJECT_HAS_CLANG_CL     - true only for clang-cl. NOTE: CMake reports
    #   COMPILER_ID=Clang for clang-cl; the distinguishing signal is
    #   COMPILER_FRONTEND_VARIANT=MSVC. There is NO ClangCl COMPILER_ID value.
    if(MSVC)
        set(PROJECT_HAS_MSVC_FRONTEND ON CACHE INTERNAL
            "Compiler accepts MSVC-style command-line (cl.exe or clang-cl)" FORCE)
    else()
        set(PROJECT_HAS_MSVC_FRONTEND OFF CACHE INTERNAL
            "Compiler accepts MSVC-style command-line (cl.exe or clang-cl)" FORCE)
    endif()

    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        set(PROJECT_HAS_MSVC_NATIVE ON CACHE INTERNAL
            "Compiler is native MSVC cl.exe" FORCE)
    else()
        set(PROJECT_HAS_MSVC_NATIVE OFF CACHE INTERNAL
            "Compiler is native MSVC cl.exe" FORCE)
    endif()

    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang"
            AND CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
        set(PROJECT_HAS_CLANG_CL ON CACHE INTERNAL
            "Compiler is Clang with MSVC frontend (clang-cl)" FORCE)
    else()
        set(PROJECT_HAS_CLANG_CL OFF CACHE INTERNAL
            "Compiler is Clang with MSVC frontend (clang-cl)" FORCE)
    endif()

    # ========================================================================
    # Toolchain Capability Detection
    # ========================================================================
    # HAVE_* cache entries are written without FORCE: the probe is the
    # default determinator, but a toolchain file, cross-compile preset, or
    # closed-build environment that pre-declares a capability matrix wins.
    # (Probing can be unreliable for cross/wrapped compilers, so giving the
    #  caller the final word is intentional.)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT MSVC)
        include(CheckCCompilerFlag)
        include(CheckCXXCompilerFlag)
        include(CheckLinkerFlag)

        check_c_compiler_flag("-fstack-clash-protection" _have_c_fstack_clash_prot)
        check_cxx_compiler_flag("-fstack-clash-protection" _have_cxx_fstack_clash_prot)
        check_c_compiler_flag("-fcf-protection=full" _have_c_fcf_prot_full)
        check_cxx_compiler_flag("-fcf-protection=full" _have_cxx_fcf_prot_full)
        check_linker_flag(C "-Wl,-z,relro,-z,now" _have_c_ld_relro_now)
        check_linker_flag(CXX "-Wl,-z,relro,-z,now" _have_cxx_ld_relro_now)
        check_linker_flag(C "-Wl,-z,defs" _have_c_ld_z_defs)
        check_linker_flag(CXX "-Wl,-z,defs" _have_cxx_ld_z_defs)

        if(_have_c_fstack_clash_prot AND _have_cxx_fstack_clash_prot)
            set(_probe_fstack_clash_prot ON)
        else()
            set(_probe_fstack_clash_prot OFF)
        endif()
        if(_have_c_fcf_prot_full AND _have_cxx_fcf_prot_full)
            set(_probe_fcf_prot_full ON)
        else()
            set(_probe_fcf_prot_full OFF)
        endif()
        if(_have_c_ld_relro_now AND _have_cxx_ld_relro_now)
            set(_probe_ld_relro_now ON)
        else()
            set(_probe_ld_relro_now OFF)
        endif()
        if(_have_c_ld_z_defs AND _have_cxx_ld_z_defs)
            set(_probe_ld_z_defs ON)
        else()
            set(_probe_ld_z_defs OFF)
        endif()

        set(HAVE_FSTACK_CLASH_PROT ${_probe_fstack_clash_prot} CACHE INTERNAL
            "Compiler supports -fstack-clash-protection")
        set(HAVE_FCF_PROT_FULL     ${_probe_fcf_prot_full}     CACHE INTERNAL
            "Compiler supports -fcf-protection=full")
        set(HAVE_LD_RELRO_NOW      ${_probe_ld_relro_now}      CACHE INTERNAL
            "Linker supports -Wl,-z,relro,-z,now")
        set(HAVE_LD_Z_DEFS         ${_probe_ld_z_defs}         CACHE INTERNAL
            "Linker supports -Wl,-z,defs")
    else()
        set(HAVE_FSTACK_CLASH_PROT OFF CACHE INTERNAL
            "Compiler supports -fstack-clash-protection")
        set(HAVE_FCF_PROT_FULL OFF CACHE INTERNAL
            "Compiler supports -fcf-protection=full")
        set(HAVE_LD_RELRO_NOW OFF CACHE INTERNAL
            "Linker supports -Wl,-z,relro,-z,now")
        set(HAVE_LD_Z_DEFS OFF CACHE INTERNAL
            "Linker supports -Wl,-z,defs")
    endif()

    # ========================================================================
    # Hard Dependencies (must exist before interface targets are created;
    # project::pal references Threads::Threads unconditionally on Linux)
    # ========================================================================
    find_package(Threads REQUIRED)

    # ========================================================================
    # Interface Targets
    # ========================================================================
    project_define_interface_targets()

    # ========================================================================
    # Preset Targets
    # ========================================================================
    project_define_preset_targets()

    # ========================================================================
    # Performance Optimization: Pre-discover Common Packages
    # ========================================================================
    # YAML is the only retained configuration format in the open-source tree.
    if(NOT TARGET yaml-cpp::yaml-cpp AND NOT TARGET yaml-cpp)
        find_package(yaml-cpp CONFIG QUIET)
    endif()

    # Threads::Threads is already a hard dep resolved above, before interface
    # target creation; no late find_package needed here.

    # ========================================================================
    # Observability
    # ========================================================================
    message(STATUS "Global language standard: C${CMAKE_C_STANDARD}, C++${CMAKE_CXX_STANDARD}")
endfunction()
