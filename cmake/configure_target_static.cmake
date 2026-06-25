# ============================================================================
# Static Library Target Configuration
# ============================================================================
# High-level configuration wrapper for STATIC library targets.
# Applies standard settings: output directories, interfaces, IDE layout.
#
# STATIC vs SHARED:
#   - STATIC: Linked at build time, code embedded in final binary
#   - SHARED: Linked at runtime, separate .so file
#
# Note: STATIC libraries do not need:
#   - RPATH (no runtime loading)
#   - Symbol visibility (all symbols resolved at link time)
#   - Semantic interposition flags (not dynamic libraries)

include_guard(GLOBAL)

include(${CMAKE_CURRENT_LIST_DIR}/configure_target_common.cmake)

# ----------------------------------------------------------------------------
# project_configure_static
# ----------------------------------------------------------------------------
# Configures a STATIC library with project-wide standard settings:
#   - Output directory: ${CMAKE_BINARY_DIR}/lib (ARCHIVE only)
#   - Common interfaces (defaults, hardening)
#   - IDE layout helpers
#
# Parameters:
#   TARGET_NAME - STATIC library target to configure
#
# Usage:
#   add_library(mylib STATIC lib.cpp)
#   project_configure_static(mylib)
#
# Note: Validates target is actually STATIC type (not SHARED or MODULE).
#
function(project_configure_static TARGET_NAME)
    # Validate target type is STATIC_LIBRARY
    block()
        get_target_property(_type ${TARGET_NAME} TYPE)
        if(NOT _type STREQUAL "STATIC_LIBRARY")
            message(FATAL_ERROR 
                "project_configure_static: target '${TARGET_NAME}' is not STATIC (TYPE=${_type})")
        endif()
    endblock()

    # Output directory: lib/ (archive files only)
    project_set_output_directory(${TARGET_NAME} "${CMAKE_BINARY_DIR}/lib" ARCHIVE)

    # Apply project-wide settings
    project_attach_common_interfaces(${TARGET_NAME})
    project_apply_ide_layout(${TARGET_NAME})
endfunction()
