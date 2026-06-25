# ============================================================================
# Module (Plugin) Target Configuration
# ============================================================================
# High-level configuration wrapper for MODULE library targets (plugins/dlopen).
# Applies standard settings: output directories, RPATH, visibility, etc.
#
# MODULE vs SHARED:
#   - MODULE: Loaded at runtime via dlopen/LoadLibrary (plugins)
#   - SHARED: Linked at build time

include_guard(GLOBAL)

include(${CMAKE_CURRENT_LIST_DIR}/configure_target_common.cmake)

# ----------------------------------------------------------------------------
# project_configure_module
# ----------------------------------------------------------------------------
# Configures a MODULE library (plugin) with project-wide standard settings:
#   - Output directory: ${CMAKE_BINARY_DIR}/plugin
#   - RPATH: $ORIGIN-based for co-installed library discovery
#   - Common interfaces (defaults, hardening)
#   - Symbol visibility: hidden (release-like builds)
#   - Optimization: -fno-semantic-interposition (release-like builds)
#   - IDE layout (Visual Studio)
#
# Parameters:
#   TARGET_NAME - MODULE library target to configure
#
# Usage:
#   add_library(myplugin MODULE plugin.cpp)
#   project_configure_module(myplugin)
#
# Note: MODULE libraries cannot be linked to other targets, only loaded at runtime.
#
function(project_configure_module TARGET_NAME)
    # Output directory: plugin/
    project_set_output_directory(${TARGET_NAME} "${CMAKE_BINARY_DIR}/plugin" LIBRARY)

    # Runtime library discovery via $ORIGIN
    project_apply_origin_rpath(${TARGET_NAME})

    # Apply project-wide settings
    project_attach_common_interfaces(${TARGET_NAME})
    # Deliberately NOT linking project::strict_link: MODULE plugins rely on the
    # host process to provide symbols at dlopen time, so -Wl,-z,defs would
    # reject every legitimate plugin. The EXE/SHARED helpers link it; we do not.
    project_apply_visibility_release(${TARGET_NAME})
    project_apply_no_semantic_interposition(${TARGET_NAME})
    project_apply_ide_layout(${TARGET_NAME})
endfunction()
