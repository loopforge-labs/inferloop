# ============================================================================
# Preset Targets Definition
# ============================================================================
# Creates INTERFACE targets for CMakePresets.json configuration.
# Allows injecting compiler/linker flags from presets into targets.
#
# Created Targets:
#   - preset::base    - Options applied to all configurations
#   - preset::debug   - Debug-specific options (gated by $<CONFIG:Debug>)
#   - preset::release - Release-like options (Release/RelWithDebInfo/MinSizeRel)
#   - preset::config  - Aggregate target (links all three above, flat)
#
# Aggregation Topology (flat, not diamond):
#
#   preset::config
#     ├── preset::base       (config-agnostic options)
#     ├── preset::debug      (Debug-gated options, atomic)
#     └── preset::release    (Release-gated options, atomic)
#
# preset::debug and preset::release deliberately do NOT link preset::base:
# that would create a diamond where base options reach the consumer via three
# paths (direct + via debug + via release) and get concatenated 3x on the
# compile/link line. Most flags are idempotent so the current PROJECT_BASE_*
# settings happen to work, but the topology would silently corrupt the build
# the first time someone adds a non-idempotent or order-sensitive flag
# (e.g. -O level, -Wl,--start-group, lib search-order options).
#
# Preset Variables (from CMakePresets.json):
#   - PROJECT_BASE_COMPILE_OPTIONS    - Base compile flags
#   - PROJECT_BASE_LINK_OPTIONS       - Base linker flags
#   - PROJECT_DEBUG_COMPILE_OPTIONS   - Debug compile flags
#   - PROJECT_DEBUG_LINK_OPTIONS      - Debug linker flags
#   - PROJECT_RELEASE_COMPILE_OPTIONS - Release compile flags
#   - PROJECT_RELEASE_LINK_OPTIONS    - Release linker flags

include_guard(GLOBAL)

# ============================================================================
# Individual Preset Target Creators
# ============================================================================

# ----------------------------------------------------------------------------
# _project_preset_release_like_config_expr
# ----------------------------------------------------------------------------
# Helper: Generator expression matching optimized non-Debug configs.
#
function(_project_preset_release_like_config_expr OUT_VAR)
    set(${OUT_VAR}
        "$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>"
        PARENT_SCOPE
    )
endfunction()

# ----------------------------------------------------------------------------
# project_define_preset_targets_base
# ----------------------------------------------------------------------------
# Creates preset::base target with configuration-agnostic options.
#
# Applied to all build configurations (Debug, Release, etc.)
#
function(project_define_preset_targets_base)
    if(TARGET preset::base)
        return()
    endif()

    add_library(preset_base INTERFACE)
    add_library(preset::base ALIAS preset_base)

    if(PROJECT_BASE_COMPILE_OPTIONS)
        target_compile_options(preset_base INTERFACE ${PROJECT_BASE_COMPILE_OPTIONS})
    endif()
    
    if(PROJECT_BASE_LINK_OPTIONS)
        target_link_options(preset_base INTERFACE ${PROJECT_BASE_LINK_OPTIONS})
    endif()
endfunction()

# ----------------------------------------------------------------------------
# project_define_preset_targets_debug
# ----------------------------------------------------------------------------
# Creates preset::debug target with Debug-specific options.
#
# Options are gated by $<CONFIG:Debug> generator expression.
#
function(project_define_preset_targets_debug)
    if(TARGET preset::debug)
        return()
    endif()

    # Atomic: carries only Debug-gated options. Base aggregation happens at
    # preset::config to keep the topology flat (see file header).
    add_library(preset_debug INTERFACE)
    add_library(preset::debug ALIAS preset_debug)

    if(PROJECT_DEBUG_COMPILE_OPTIONS)
        target_compile_options(preset_debug INTERFACE 
            $<$<CONFIG:Debug>:${PROJECT_DEBUG_COMPILE_OPTIONS}>
        )
    endif()
    
    if(PROJECT_DEBUG_LINK_OPTIONS)
        target_link_options(preset_debug INTERFACE 
            $<$<CONFIG:Debug>:${PROJECT_DEBUG_LINK_OPTIONS}>
        )
    endif()
endfunction()

# ----------------------------------------------------------------------------
# project_define_preset_targets_release
# ----------------------------------------------------------------------------
# Creates preset::release target with release-like options.
#
# Options are gated by Release/RelWithDebInfo/MinSizeRel generator expressions.
#
function(project_define_preset_targets_release)
    if(TARGET preset::release)
        return()
    endif()

    # Atomic: carries only release-config-gated options. Base aggregation
    # happens at preset::config to keep the topology flat (see file header).
    add_library(preset_release INTERFACE)
    add_library(preset::release ALIAS preset_release)
    _project_preset_release_like_config_expr(_release_like_cfg)

    if(PROJECT_RELEASE_COMPILE_OPTIONS)
        target_compile_options(preset_release INTERFACE 
            $<${_release_like_cfg}:${PROJECT_RELEASE_COMPILE_OPTIONS}>
        )
    endif()
    
    if(PROJECT_RELEASE_LINK_OPTIONS)
        target_link_options(preset_release INTERFACE 
            $<${_release_like_cfg}:${PROJECT_RELEASE_LINK_OPTIONS}>
        )
    endif()
endfunction()

# ----------------------------------------------------------------------------
# project_define_preset_targets_all
# ----------------------------------------------------------------------------
# Creates preset::config aggregate target linking all preset targets.
#
# Combines base, debug, and release options. Configuration-specific options
# are automatically activated by generator expressions.
#
function(project_define_preset_targets_all)
    if(TARGET preset::config)
        return()
    endif()

    add_library(preset_config INTERFACE)
    add_library(preset::config ALIAS preset_config)

    target_link_libraries(preset_config INTERFACE
        $<TARGET_NAME_IF_EXISTS:preset::base>
        $<TARGET_NAME_IF_EXISTS:preset::debug>
        $<TARGET_NAME_IF_EXISTS:preset::release>
    )
endfunction()

# ============================================================================
# Main Orchestrator
# ============================================================================

# ----------------------------------------------------------------------------
# project_define_preset_targets
# ----------------------------------------------------------------------------
# Creates all preset targets in correct dependency order.
#
# Call this once during project setup (typically in setup_global_options.cmake).
#
# Usage:
#   project_define_preset_targets()
#   # Then link to targets:
#   target_link_libraries(mylib PRIVATE preset::config)
#
function(project_define_preset_targets)
    project_define_preset_targets_base()
    project_define_preset_targets_debug()
    project_define_preset_targets_release()
    project_define_preset_targets_all()
endfunction()
