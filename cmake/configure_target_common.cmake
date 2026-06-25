# ============================================================================
# Common Target Configuration Helpers
# ============================================================================
# Functions for applying common configurations to targets:
# - Interface linking, visibility, RPATH, IDE layout, optimizations, etc.

include_guard(GLOBAL)

# ----------------------------------------------------------------------------
# Helper macro: Validate target exists
# ----------------------------------------------------------------------------
macro(_validate_target FUNC_NAME TARGET_NAME)
    if(NOT TARGET ${TARGET_NAME})
        message(FATAL_ERROR "${FUNC_NAME}: target '${TARGET_NAME}' does not exist")
    endif()
endmacro()

# ----------------------------------------------------------------------------
# _project_common_release_like_config_expr
# ----------------------------------------------------------------------------
# Helper: Generator expression matching optimized non-Debug configs.
#
# Matches Release, RelWithDebInfo, and MinSizeRel so helpers behave consistently
# across single-config and multi-config generators.
#
function(_project_common_release_like_config_expr OUT_VAR)
    set(${OUT_VAR}
        "$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>"
        PARENT_SCOPE
    )
endfunction()

# ============================================================================
# Interface & Defaults
# ============================================================================

# ----------------------------------------------------------------------------
# project_attach_common_interfaces
# ----------------------------------------------------------------------------
# Links target to project-wide interface libraries (defaults, hardening, etc.)
#
# Parameters:
#   TARGET_NAME - Target to configure
#
# Note: project::defaults includes project::hardening, which provides:
#   - Release-like: production hardening (stack-protector, FORTIFY, RELRO)
#   - Debug: sanitizers (ASAN/TSAN/LSAN/UBSAN) via CMakePresets.json
#
function(project_attach_common_interfaces TARGET_NAME)
    _validate_target(${CMAKE_CURRENT_FUNCTION} ${TARGET_NAME})
    
    target_link_libraries(${TARGET_NAME} PRIVATE
        $<TARGET_NAME_IF_EXISTS:project::defaults>
    )
endfunction()

# ============================================================================
# Symbol Visibility & Optimization
# ============================================================================

# ----------------------------------------------------------------------------
# project_apply_visibility_release
# ----------------------------------------------------------------------------
# Hides symbols in release-like builds unless caller has already pinned the
# visibility properties.
#
# Implementation note (control plane == data plane):
#   Previous revision read CXX_VISIBILITY_PRESET / VISIBILITY_INLINES_HIDDEN
#   to decide "already configured?" but wrote -fvisibility=hidden via
#   target_compile_options instead of those properties. The check and the
#   write lived on two different state planes, so the "idempotent" branch
#   never observed its own prior writes - repeated calls would silently
#   stack duplicate flags.
#
#   We now write the canonical target properties on both planes. CMake
#   translates them to -fvisibility=hidden / -fvisibility-inlines-hidden on
#   GCC/Clang in the retained Linux toolchain.
#
function(project_apply_visibility_release TARGET_NAME)
    _validate_target(${CMAKE_CURRENT_FUNCTION} ${TARGET_NAME})

    get_target_property(_vis_preset ${TARGET_NAME} CXX_VISIBILITY_PRESET)
    get_target_property(_vis_inline ${TARGET_NAME} VISIBILITY_INLINES_HIDDEN)

    if(NOT _vis_preset STREQUAL "_vis_preset-NOTFOUND"
            OR NOT _vis_inline STREQUAL "_vis_inline-NOTFOUND")
        return()
    endif()

    # Release-like gating: CXX_VISIBILITY_PRESET only accepts a static enum
    # value (default/hidden/protected/internal) - generator expressions are
    # NOT supported there. So we branch at configure time:
    #   - Single-config generators (Ninja, Make): inspect CMAKE_BUILD_TYPE.
    #   - Multi-config generators (VS, Xcode): we cannot defer to a genex on
    #     this property, so we apply hidden unconditionally for the target;
    #     Debug configs in multi-config builds are uncommon for release
    #     hardening anyway. Visibility under Debug remains debuggable via
    #     symbol tables (-g), only the dynamic export table is narrowed.
    get_property(_is_multi GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
    if(_is_multi)
        set_target_properties(${TARGET_NAME} PROPERTIES
            CXX_VISIBILITY_PRESET     hidden
            VISIBILITY_INLINES_HIDDEN ON
        )
        return()
    endif()

    set(_release_like_types Release RelWithDebInfo MinSizeRel)
    if(CMAKE_BUILD_TYPE IN_LIST _release_like_types)
        set_target_properties(${TARGET_NAME} PROPERTIES
            CXX_VISIBILITY_PRESET     hidden
            VISIBILITY_INLINES_HIDDEN ON
        )
    endif()
endfunction()

# ----------------------------------------------------------------------------
# project_apply_no_semantic_interposition
# ----------------------------------------------------------------------------
# Optimizes dynamic libraries by reducing symbol interposition overhead.
#
# Applies -fno-semantic-interposition in release-like builds (GCC/Clang).
#
function(project_apply_no_semantic_interposition TARGET_NAME)
    _validate_target(${CMAKE_CURRENT_FUNCTION} ${TARGET_NAME})
    _project_common_release_like_config_expr(_release_like_cfg)
    
    target_compile_options(${TARGET_NAME} PRIVATE
        $<$<AND:$<NOT:$<CXX_COMPILER_ID:MSVC>>,${_release_like_cfg}>:
            -fno-semantic-interposition
        >
    )
endfunction()

# ============================================================================
# RPATH Configuration
# ============================================================================

# ----------------------------------------------------------------------------
# project_apply_origin_rpath
# ----------------------------------------------------------------------------
# Embeds $ORIGIN/../lib RPATH for retained Linux runtime library discovery.
#
# Suitable for MODULE/SHARED libraries co-installed with executables.
#
function(project_apply_origin_rpath TARGET_NAME)
    _validate_target(${CMAKE_CURRENT_FUNCTION} ${TARGET_NAME})

    set_target_properties(${TARGET_NAME} PROPERTIES
        INSTALL_RPATH               "\$ORIGIN/../lib"
        BUILD_RPATH                 "\$ORIGIN/../lib"
        INSTALL_RPATH_USE_LINK_PATH TRUE
        BUILD_RPATH_USE_ORIGIN      TRUE
    )
endfunction()

# ============================================================================
# IDE Integration (MSVC)
# ============================================================================

# ----------------------------------------------------------------------------
# project_apply_ide_layout
# ----------------------------------------------------------------------------
# Configures Visual Studio solution explorer tree structure.
#
# Organizes source files, headers, and PCH files into logical groups.
#
# Note: Uses GLOB_RECURSE for IDE layout only (not build-critical).
#
function(project_apply_ide_layout TARGET_NAME)
    _validate_target(${CMAKE_CURRENT_FUNCTION} ${TARGET_NAME})
    
    if(NOT MSVC)
        return()
    endif()

    # Source files tree
    block()
        get_target_property(_src_dir ${TARGET_NAME} SOURCE_DIR)
        if(_src_dir)
            file(GLOB_RECURSE _tree_files
                "${_src_dir}/*.c"
                "${_src_dir}/*.cpp"
                "${_src_dir}/*.h"
                "${_src_dir}/*.hpp"
                "${_src_dir}/*.inl"
            )
            if(_tree_files)
                source_group(TREE "${_src_dir}" FILES ${_tree_files})
            endif()
        endif()
    endblock()

    # FILE_SET HEADERS (CMake 3.23+)
    block()
        get_target_property(_header_sets ${TARGET_NAME} HEADER_SETS)
        get_target_property(_src_dir ${TARGET_NAME} SOURCE_DIR)
        if(_header_sets AND _src_dir)
            foreach(_set IN LISTS _header_sets)
                get_target_property(_set_files ${TARGET_NAME} HEADER_SET_${_set})
                if(_set_files)
                    source_group(TREE "${_src_dir}" FILES ${_set_files})
                endif()
            endforeach()
        endif()
    endblock()

    # Precompiled headers
    block()
        get_target_property(_bin_dir ${TARGET_NAME} BINARY_DIR)
        if(_bin_dir)
            file(GLOB_RECURSE _pch_files
                "${_bin_dir}/CMakeFiles/${TARGET_NAME}.dir/*/cmake_pch.cxx"
                "${_bin_dir}/CMakeFiles/${TARGET_NAME}.dir/cmake_pch.cxx"
                "${_bin_dir}/CMakeFiles/${TARGET_NAME}.dir/*/cmake_pch.hxx"
                "${_bin_dir}/CMakeFiles/${TARGET_NAME}.dir/cmake_pch.hxx"
            )
            if(_pch_files)
                source_group("Precompile Header File" FILES ${_pch_files})
            endif()
        endif()
    endblock()
endfunction()

# ============================================================================
# Output Directory Control
# ============================================================================

# ----------------------------------------------------------------------------
# project_set_output_directory
# ----------------------------------------------------------------------------
# Sets output directories for all common build configurations.
#
# Parameters:
#   TARGET_NAME - Target to configure
#   OUTPUT_DIR  - Directory path
#   ARGN        - Property types: LIBRARY, ARCHIVE, RUNTIME
#
# Usage:
#   project_set_output_directory(mylib ${CMAKE_BINARY_DIR}/lib LIBRARY ARCHIVE)
#
function(project_set_output_directory TARGET_NAME OUTPUT_DIR)
    _validate_target(${CMAKE_CURRENT_FUNCTION} ${TARGET_NAME})

    # Validate property names up front; CMake silently accepts arbitrary
    # *_OUTPUT_DIRECTORY values (custom target properties are legal), so a
    # typo here would no-op silently and the artifact would land in the
    # default location.
    set(_valid_props LIBRARY ARCHIVE RUNTIME)
    foreach(_prop IN LISTS ARGN)
        if(NOT _prop IN_LIST _valid_props)
            string(JOIN ", " _valid_str ${_valid_props})
            message(FATAL_ERROR
                "project_set_output_directory(${TARGET_NAME}): invalid property "
                "type '${_prop}'. Expected one of: ${_valid_str}")
        endif()
    endforeach()

    set(_known_configs Debug Release RelWithDebInfo MinSizeRel)
    if(CMAKE_CONFIGURATION_TYPES)
        list(APPEND _known_configs ${CMAKE_CONFIGURATION_TYPES})
        list(REMOVE_DUPLICATES _known_configs)
    endif()

    foreach(_prop IN LISTS ARGN)
        set_target_properties(${TARGET_NAME} PROPERTIES ${_prop}_OUTPUT_DIRECTORY "${OUTPUT_DIR}")

        foreach(_cfg IN LISTS _known_configs)
            string(TOUPPER "${_cfg}" _cfg_upper)
            set_target_properties(${TARGET_NAME} PROPERTIES
                ${_prop}_OUTPUT_DIRECTORY_${_cfg_upper} "${OUTPUT_DIR}"
            )
        endforeach()
    endforeach()
endfunction()
