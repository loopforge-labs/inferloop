# ============================================================================
# Interface Targets Definitions
# ============================================================================
# Implementation of all project-wide INTERFACE library targets.
# 
# This file contains the actual target creation logic called by
# define_interface_targets.cmake. Each function creates one or more
# INTERFACE targets that encapsulate compiler flags, definitions, and
# link libraries.
#
# Created Targets:
#   Core Categories:
#     - project::language    - C/C++ standard, exceptions, RTTI
#     - project::warnings    - Warning management (enable + suppress + werror)
#     - project::hardening   - Security hardening + sanitizers
#     - project::platform    - Retained Linux runtime macros
#     - project::features    - Selected implementation macros
#     - project::strict_link - Strict undefined-symbol enforcement (-z,defs).
#                              Linked only by EXE / SHARED helpers - NOT by
#                              project::defaults, since MODULE (dlopen plugin)
#                              targets are structurally incompatible with it.
#   
#   Utilities:
#     - project::defaults   - Aggregate of all core targets (without strict_link)
#     - project::pal        - Retained Linux runtime system libraries
#     - pal::linux
#
include_guard(GLOBAL)

# ============================================================================
# Helper Functions (Internal)
# ============================================================================

# ----------------------------------------------------------------------------
# _project_define_pal
# ----------------------------------------------------------------------------
# Helper: Creates a PAL-oriented INTERFACE target with conditional linking.
#
# Parameters:
#   name      - Target name (without alias)
#   condition - Generator expression condition
#   ARGN      - Libraries to link (conditionally)
#
function(_project_define_pal name condition)
    if(NOT TARGET ${name})
        add_library(${name} INTERFACE)
    endif()
    
    foreach(item IN LISTS ARGN)
        if(item STREQUAL "")
            continue()
        endif()
        target_link_libraries(${name} INTERFACE $<$<${condition}>:${item}>)
    endforeach()
endfunction()

# ----------------------------------------------------------------------------
# _project_interface_release_like_config_expr
# ----------------------------------------------------------------------------
# Helper: Generator expression matching optimized non-Debug configs.
#
function(_project_interface_release_like_config_expr OUT_VAR)
    set(${OUT_VAR}
        "$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>"
        PARENT_SCOPE
    )
endfunction()

# ============================================================================
# Aggregate Target
# ============================================================================

# ----------------------------------------------------------------------------
# project_define_interface_targets_defaults
# ----------------------------------------------------------------------------
# Creates project::defaults aggregate target linking all core targets.
#
# This is the main entry point for standard project configuration.
# Links: language, warnings, platform, features, hardening, preset::config
#
function(project_define_interface_targets_defaults)
    if(TARGET project::defaults)
        return()
    endif()

    add_library(project_defaults INTERFACE)
    add_library(project::defaults ALIAS project_defaults)

    # Link all core interface targets
    target_link_libraries(project_defaults INTERFACE
        project::language      # C++ standard, exceptions, RTTI, compiler compliance
        project::warnings      # Unified warning management (enable + suppress + werror)
        project::platform      # Platform-specific macros and system settings
        project::features      # Retained implementation-selection macros
        project::hardening     # Security hardening (stack protection, FORTIFY, sanitizers)
        project::pal           # Retained Linux runtime system libraries
        $<TARGET_NAME_IF_EXISTS:preset::config>  # User-defined preset overrides (if exists)
    )
endfunction()

# ============================================================================
# Language & Compiler Configuration
# ============================================================================

# ----------------------------------------------------------------------------
# project_define_interface_targets_language
# ----------------------------------------------------------------------------
# Creates project::language target with C/C++ standard and compiler behavior.
#
# Configures:
#   - C and C++ standards via compile features (no-op on targets with no
#     sources of the corresponding language - safe to apply uniformly)
#   - Standard compliance (permissive mode, preprocessor)
#   - Exceptions (enabled by default)
#   - RTTI (enabled by default)
#
# Requires: PROJECT_C_FEATURE and PROJECT_CXX_FEATURE must be set before calling
#
# Compiler frontend handling: MSVC-style flags (/permissive-, /Zc:..., /bigobj,
#   /FC, /EHsc, /GR) are accepted by both native cl.exe and clang-cl, so they
#   gate on PROJECT_HAS_MSVC_FRONTEND. /MP (multi-process compile) is native-
#   MSVC-only and gates on PROJECT_HAS_MSVC_NATIVE.
#
function(project_define_interface_targets_language)
    if(TARGET project::language)
        return()
    endif()
    
    add_library(project_language INTERFACE)
    add_library(project::language ALIAS project_language)

    if(NOT PROJECT_C_FEATURE)
        message(FATAL_ERROR
            "PROJECT_C_FEATURE not set. Call project_setup_language_standards() first.")
    endif()
    if(NOT PROJECT_CXX_FEATURE)
        message(FATAL_ERROR 
            "PROJECT_CXX_FEATURE not set. Call project_setup_language_standards() first.")
    endif()

    # Language standards and features
    target_compile_features(project_language INTERFACE
        ${PROJECT_C_FEATURE}
        ${PROJECT_CXX_FEATURE}
    )
    target_compile_definitions(project_language INTERFACE
        CPP_STANDARD=${CMAKE_CXX_STANDARD}
    )

    # Compiler behavior: standard compliance, exceptions, RTTI
    set(_msvc_frontend "$<BOOL:${PROJECT_HAS_MSVC_FRONTEND}>")
    set(_msvc_native "$<BOOL:${PROJECT_HAS_MSVC_NATIVE}>")
    set(_not_msvc_frontend "$<NOT:${_msvc_frontend}>")

    target_compile_options(project_language INTERFACE
        # Strict-mode + preprocessor compliance (cl.exe AND clang-cl)
        $<$<COMPILE_LANGUAGE:C,CXX>:$<${_msvc_frontend}:/permissive-;/Zc:preprocessor>>

        # /MP is native-MSVC-only (clang-cl does not implement it).
        $<$<COMPILE_LANGUAGE:C,CXX>:$<${_msvc_native}:/MP>>

        # C++-specific MSVC-frontend tunables
        $<$<COMPILE_LANGUAGE:CXX>:$<${_msvc_frontend}:/Zc:__cplusplus;/bigobj;/FC>>

        # Exceptions: explicitly enable (default, but explicit is better)
        $<$<COMPILE_LANGUAGE:CXX>:
            $<${_not_msvc_frontend}:-fexceptions>
            $<${_msvc_frontend}:/EHsc>
        >

        # RTTI: explicitly enable (default, but explicit is better)
        $<$<COMPILE_LANGUAGE:CXX>:
            $<${_not_msvc_frontend}:-frtti>
            $<${_msvc_frontend}:/GR>
        >
    )
endfunction()

# ============================================================================
# Warning Management
# ============================================================================

# ----------------------------------------------------------------------------
# project_define_interface_targets_warnings
# ----------------------------------------------------------------------------
# Creates project::warnings target with unified warning management.
#
# Three-step configuration:
#   1. Base warnings (enable comprehensive warnings)
#   2. Suppressions (disable specific warnings)
#   3. Werror (treat warnings as errors)
#
# Preset Variables:
#   - PROJECT_WARNINGS_CFLAGS       - C warning flags
#   - PROJECT_WARNINGS_CXXFLAGS     - C++ warning flags
#   - PROJECT_SUPPRESSIONS_CFLAGS   - C warning suppressions
#   - PROJECT_SUPPRESSIONS_CXXFLAGS - C++ warning suppressions
#   - PROJECT_WERROR_CFLAGS         - C werror flags
#   - PROJECT_WERROR_CXXFLAGS       - C++ werror flags
#
function(project_define_interface_targets_warnings)
    if(TARGET project::warnings)
        return()
    endif()

    add_library(project_warnings INTERFACE)
    add_library(project::warnings ALIAS project_warnings)

    # Step 1: Enable base warnings (fallback to strict defaults if not set in presets)
    if(PROJECT_WARNINGS_CFLAGS)
        target_compile_options(project_warnings INTERFACE
            $<$<COMPILE_LANGUAGE:C>:${PROJECT_WARNINGS_CFLAGS}>
        )
    else()
        target_compile_options(project_warnings INTERFACE
            $<$<COMPILE_LANGUAGE:C>:
                $<$<C_COMPILER_ID:MSVC>:/W4>
                $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Wall;-Wextra;-Wpedantic>
            >
        )
    endif()

    if(PROJECT_WARNINGS_CXXFLAGS)
        target_compile_options(project_warnings INTERFACE
            $<$<COMPILE_LANGUAGE:CXX>:${PROJECT_WARNINGS_CXXFLAGS}>
        )
    else()
        target_compile_options(project_warnings INTERFACE
            $<$<COMPILE_LANGUAGE:CXX>:
                $<$<CXX_COMPILER_ID:MSVC>:/W4>
                $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall;-Wextra;-Wpedantic>
            >
        )
    endif()

    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 16)
        target_compile_options(project_warnings INTERFACE
            $<$<COMPILE_LANGUAGE:CXX>:
                -Wunused-but-set-variable=3;
                -Wunused-but-set-parameter=3;
                -Wzero-as-null-pointer-constant;
                -Wimplicit-fallthrough=5;
                -Walloc-zero;
                -Wredundant-move
            >
        )
    endif()

    # Step 2: Apply warning suppressions (specific warnings to disable)
    if(PROJECT_SUPPRESSIONS_CFLAGS OR PROJECT_SUPPRESSIONS_CXXFLAGS)
        target_compile_options(project_warnings INTERFACE
            $<$<COMPILE_LANGUAGE:C>:${PROJECT_SUPPRESSIONS_CFLAGS}>
            $<$<COMPILE_LANGUAGE:CXX>:${PROJECT_SUPPRESSIONS_CXXFLAGS}>
        )
    endif()

    # Step 3: Apply werror (treat warnings as errors) - controlled by preset
    if(PROJECT_WERROR_CFLAGS OR PROJECT_WERROR_CXXFLAGS)
        target_compile_options(project_warnings INTERFACE
            $<$<COMPILE_LANGUAGE:C>:${PROJECT_WERROR_CFLAGS}>
            $<$<COMPILE_LANGUAGE:CXX>:${PROJECT_WERROR_CXXFLAGS}>
        )
    endif()

endfunction()

# ============================================================================
# Security Hardening & Sanitizers
# ============================================================================

# ----------------------------------------------------------------------------
# project_define_interface_targets_hardening
# ----------------------------------------------------------------------------
# Creates project::hardening target with security hardening and sanitizers.
#
# Release-like Configuration:
#   - Stack protector (strong)
#   - Stack clash protection
#   - Control-flow protection
#   - FORTIFY_SOURCE=2
#   - RELRO (full)
#   - Function/data sections + gc-sections
#
# Debug Configuration (Sanitizers from presets):
#   - AddressSanitizer (ENABLE_ASAN)
#   - UndefinedBehaviorSanitizer (ENABLE_UBSAN)
#   - ThreadSanitizer (ENABLE_TSAN, exclusive with ASAN)
#   - LeakSanitizer (ENABLE_LSAN, exclusive with ASAN)
#
function(project_define_interface_targets_hardening)
    if(TARGET project::hardening)
        return()
    endif()
    
    add_library(project_hardening INTERFACE)
    add_library(project::hardening ALIAS project_hardening)
    _project_interface_release_like_config_expr(_release_like_cfg)

    # ========================================================================
    # Release-like: Production hardening (always enabled)
    # ========================================================================
    target_compile_options(project_hardening INTERFACE
        $<$<AND:${_release_like_cfg},$<PLATFORM_ID:Linux>>:
            -fstack-protector-strong
            $<$<BOOL:${HAVE_FSTACK_CLASH_PROT}>:-fstack-clash-protection>
            $<$<BOOL:${HAVE_FCF_PROT_FULL}>:-fcf-protection=full>
            -ffunction-sections
            -fdata-sections
        >
    )

    target_compile_definitions(project_hardening INTERFACE
        $<$<AND:${_release_like_cfg},$<PLATFORM_ID:Linux>>:_FORTIFY_SOURCE=2>
    )

    target_link_options(project_hardening INTERFACE
        $<$<AND:${_release_like_cfg},$<PLATFORM_ID:Linux>>:
            $<$<BOOL:${HAVE_LD_RELRO_NOW}>:-Wl,-z,relro,-z,now>
            -Wl,--gc-sections
            -Wl,--as-needed
        >
    )
    # NOTE: -Wl,-z,defs lives in project::strict_link, not here. MODULE plugins
    # inherit project::hardening via project::defaults but must remain free of
    # the strict-undefined-symbol constraint; that flag is opt-in per target
    # type (EXE / SHARED).

    # ========================================================================
    # Debug: Sanitizers (controlled by ENABLE_* in CMakePresets.json)
    # Only applied in Debug configuration, never in release-like configs
    # ========================================================================

    # Generator expression helpers.
    #
    # Compiler ID truth table (CMake reports):
    #   native cl.exe : COMPILER_ID=MSVC,  FRONTEND_VARIANT=MSVC, MSVC=ON
    #   clang-cl      : COMPILER_ID=Clang, FRONTEND_VARIANT=MSVC, MSVC=ON
    #   regular clang : COMPILER_ID=Clang, FRONTEND_VARIANT=GNU
    #   GCC           : COMPILER_ID=GNU,   FRONTEND_VARIANT=GNU
    #
    # There is NO `ClangCl` COMPILER_ID value - the previous _is_clang_cl genex
    # comparing against that string was dead code (always false), silently
    # disabling clang-cl sanitizer flags. The boolean cache vars below are
    # computed deterministically in setup_global_options.cmake.
    block()
        set(_cfg_debug "$<CONFIG:Debug>")
        set(_is_msvc_native "$<BOOL:${PROJECT_HAS_MSVC_NATIVE}>")     # cl.exe only
        set(_is_clang "$<STREQUAL:$<CXX_COMPILER_ID>,Clang>")         # regular clang + clang-cl
        set(_is_gcc_style "$<NOT:${_is_msvc_native}>")                # supports -fsanitize=*
        set(_is_gcc_only "$<AND:${_is_gcc_style},$<NOT:${_is_clang}>>")

        # AddressSanitizer
        target_compile_options(project_hardening INTERFACE
            $<$<AND:${_cfg_debug},$<BOOL:${ENABLE_ASAN}>>:
                $<${_is_clang}:-fsanitize=address;-fsanitize-address-use-after-scope>
                $<${_is_gcc_only}:-fsanitize=address>
                $<${_is_msvc_native}:/fsanitize=address>
            >
        )
        target_link_options(project_hardening INTERFACE
            $<$<AND:${_cfg_debug},$<BOOL:${ENABLE_ASAN}>>:
                $<${_is_msvc_native}:/DEBUG>
                $<LINK_ONLY:$<${_is_clang}:-fsanitize=address>>
                $<LINK_ONLY:$<${_is_gcc_only}:-fsanitize=address>>
            >
        )

        # UndefinedBehaviorSanitizer (enabled when ASAN or UBSAN is ON)
        target_compile_options(project_hardening INTERFACE
            $<$<AND:${_cfg_debug},$<OR:$<BOOL:${ENABLE_ASAN}>,$<BOOL:${ENABLE_UBSAN}>>>:
                $<${_is_gcc_style}:-fsanitize=undefined;-fsanitize=bounds;-fsanitize=alignment>
            >
        )

        # Pointer checks (always on Clang, require ASan on GCC)
        target_compile_options(project_hardening INTERFACE
            $<$<AND:${_cfg_debug},$<OR:$<BOOL:${ENABLE_ASAN}>,$<BOOL:${ENABLE_UBSAN}>>>:
                $<${_is_clang}:-fsanitize=pointer-compare;-fsanitize=pointer-subtract>
                $<${_is_gcc_only}:$<$<BOOL:${ENABLE_ASAN}>:-fsanitize=pointer-compare;-fsanitize=pointer-subtract>>
            >
        )
        target_link_options(project_hardening INTERFACE
            $<$<AND:${_cfg_debug},$<OR:$<BOOL:${ENABLE_ASAN}>,$<BOOL:${ENABLE_UBSAN}>>>:
                $<LINK_ONLY:$<${_is_clang}:-fsanitize=undefined;-fsanitize=bounds;-fsanitize=alignment;-fsanitize=pointer-compare;-fsanitize=pointer-subtract>>
                $<LINK_ONLY:$<${_is_gcc_only}:-fsanitize=undefined;-fsanitize=bounds;-fsanitize=alignment;$<$<BOOL:${ENABLE_ASAN}>:-fsanitize=pointer-compare;-fsanitize=pointer-subtract>>>
            >
        )

        # ThreadSanitizer (exclusive with ASAN)
        target_compile_options(project_hardening INTERFACE
            $<$<AND:${_cfg_debug},$<BOOL:${ENABLE_TSAN}>,$<NOT:$<BOOL:${ENABLE_ASAN}>>>:
                $<${_is_gcc_style}:-fsanitize=thread>
            >
        )
        target_link_options(project_hardening INTERFACE
            $<$<AND:${_cfg_debug},$<BOOL:${ENABLE_TSAN}>,$<NOT:$<BOOL:${ENABLE_ASAN}>>>:
                $<LINK_ONLY:$<${_is_gcc_style}:-fsanitize=thread>>
            >
        )

        # LeakSanitizer (exclusive with ASAN, as ASAN includes leak detection)
        target_compile_options(project_hardening INTERFACE
            $<$<AND:${_cfg_debug},$<BOOL:${ENABLE_LSAN}>,$<NOT:$<BOOL:${ENABLE_ASAN}>>>:
                $<${_is_gcc_style}:-fsanitize=leak>
            >
        )
        target_link_options(project_hardening INTERFACE
            $<$<AND:${_cfg_debug},$<BOOL:${ENABLE_LSAN}>,$<NOT:$<BOOL:${ENABLE_ASAN}>>>:
                $<LINK_ONLY:$<${_is_gcc_style}:-fsanitize=leak>>
            >
        )
    endblock()

endfunction()

# ============================================================================
# Strict Link (opt-in, EXE/SHARED only - NOT MODULE)
# ============================================================================

# ----------------------------------------------------------------------------
# project_define_interface_targets_strict_link
# ----------------------------------------------------------------------------
# Creates project::strict_link, an INTERFACE target that adds -Wl,-z,defs to
# the link line so every undefined symbol must be resolved at link time.
#
# Why a dedicated target (and not part of project::hardening / project::defaults):
#   MODULE libraries (dlopen-loaded plugins) routinely depend on the host
#   process or sibling MODULEs to provide symbols at runtime, by design.
#   Forcing -z,defs on MODULE link lines breaks the plugin contract. Because
#   project::defaults is consumed by EXE / SHARED / MODULE alike, the strict-
#   link flag must live OUTSIDE project::defaults and be opt-in per target
#   type. EXE / SHARED helpers attach it; the MODULE helper deliberately does
#   not.
#
# Policy boundary:
#   "Do I want strict undefined-symbol checking?" is a project policy choice,
#   so the toggle lives in CMakePresets.json (PROJECT_STRICT_UNDEFINED_SYMBOLS,
#   default ON in linux-base). Whether the linker actually supports -z,defs is
#   a deterministic toolchain fact and is detected via HAVE_LD_Z_DEFS in
#   setup_global_options.cmake.
#
function(project_define_interface_targets_strict_link)
    if(TARGET project::strict_link)
        return()
    endif()

    add_library(project_strict_link INTERFACE)
    add_library(project::strict_link ALIAS project_strict_link)

    _project_interface_release_like_config_expr(_release_like_cfg)

    target_link_options(project_strict_link INTERFACE
        $<$<AND:${_release_like_cfg},$<PLATFORM_ID:Linux>,$<BOOL:${PROJECT_STRICT_UNDEFINED_SYMBOLS}>,$<BOOL:${HAVE_LD_Z_DEFS}>>:
            -Wl,-z,defs
        >
    )
endfunction()

# ============================================================================
# Platform Identification
# ============================================================================

# ----------------------------------------------------------------------------
# project_define_interface_targets_platform
# ----------------------------------------------------------------------------
# Creates project::platform target with retained Linux runtime macros.
#
# Defines:
#   - Byte order (RUNTIME_CORE_BIG_ENDIAN / RUNTIME_CORE_LITTLE_ENDIAN)
#   - Architecture bitness (TARGET_64BIT / TARGET_32BIT)
#   - Linux runtime macros (_GNU_SOURCE, _LINUX_PLATFORM_)
#
function(project_define_interface_targets_platform)
    if(TARGET project::platform)
        return()
    endif()
    
    add_library(project_platform INTERFACE)
    add_library(project::platform ALIAS project_platform)

    # System-specific macros and definitions
    target_compile_definitions(project_platform INTERFACE
        # Byte order
        $<$<BOOL:${TARGET_BIG_ENDIAN}>:RUNTIME_CORE_BIG_ENDIAN>
        $<$<NOT:$<BOOL:${TARGET_BIG_ENDIAN}>>:RUNTIME_CORE_LITTLE_ENDIAN>

        # Architecture bitness
        $<$<STREQUAL:${TARGET_ARCH_BITS},64>:TARGET_64BIT>
        $<$<STREQUAL:${TARGET_ARCH_BITS},32>:TARGET_32BIT>

        # Retained Linux runtime macros
        $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>
        $<$<PLATFORM_ID:Linux>:_LINUX_PLATFORM_>
    )
endfunction()

# ============================================================================
# Feature Toggles
# ============================================================================

# ----------------------------------------------------------------------------
# project_define_interface_targets_features
# ----------------------------------------------------------------------------
# Creates project::features target with feature toggle macros.
#
function(project_define_interface_targets_features)
    if(TARGET project::features)
        return()
    endif()
    
    add_library(project_features INTERFACE)
    add_library(project::features ALIAS project_features)

    target_compile_definitions(project_features INTERFACE USE_CONFIG_FILE_YAML)

endfunction()

# ============================================================================
# Linux Runtime Libraries
# ============================================================================

# ----------------------------------------------------------------------------
# project_define_interface_targets_pal
# ----------------------------------------------------------------------------
# Creates the retained Linux system-library target used by the trimmed tree.
#
# Created Targets:
#   - pal::linux   - Linux system libraries (Threads, dl, atomic)
#   - project::pal - Aggregate alias to the retained Linux PAL target
#
function(project_define_interface_targets_pal)
    # Build Linux library list for the retained runtime path.
    set(_linux_libs
        Threads::Threads
        dl
        atomic
    )
    _project_define_pal(pal_linux PLATFORM_ID:Linux ${_linux_libs})
    if(NOT TARGET pal::linux)
        add_library(pal::linux ALIAS pal_linux)
    endif()

    # Create aggregate project::pal target.
    if(NOT TARGET project::pal)
        add_library(project_pal INTERFACE)
        add_library(project::pal ALIAS project_pal)
        target_link_libraries(project_pal INTERFACE
            $<TARGET_NAME_IF_EXISTS:pal::linux>
        )
    endif()
endfunction()
