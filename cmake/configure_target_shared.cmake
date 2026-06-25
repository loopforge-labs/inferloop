# ============================================================================
# Shared Library Target Configuration
# ============================================================================
# High-level configuration wrapper for linkable SHARED library targets.
# Applies standard settings: output directories, RPATH, visibility, etc.
#
# SHARED vs MODULE:
#   - SHARED: Linked by other targets via `target_link_libraries()`
#   - MODULE: Loaded at runtime via `dlopen()`/`LoadLibrary()` (plugins)

include_guard(GLOBAL)

include(${CMAKE_CURRENT_LIST_DIR}/configure_target_common.cmake)

# ----------------------------------------------------------------------------
# project_configure_shared
# ----------------------------------------------------------------------------
# Configures a SHARED library with project-wide standard settings:
#   - Output directory: ${CMAKE_BINARY_DIR}/lib (LIBRARY + ARCHIVE)
#   - RPATH: $ORIGIN-based for co-installed library discovery
#   - Common interfaces (defaults, hardening)
#   - Symbol visibility: hidden (release-like builds)
#   - Optimization: -fno-semantic-interposition (release-like builds)
#   - IDE layout (Visual Studio)
#   - Runtime dependency tracking
#
# Parameters:
#   TARGET_NAME - SHARED library target to configure
#
# Usage:
#   add_library(mylib SHARED lib.cpp)
#   project_configure_shared(mylib)
#
# Note: Validates target is exactly SHARED type (not MODULE or STATIC).
#
function(project_configure_shared TARGET_NAME)
    # Validate target type is SHARED_LIBRARY
    block()
        get_target_property(_type ${TARGET_NAME} TYPE)
        if(NOT _type STREQUAL "SHARED_LIBRARY")
            message(FATAL_ERROR 
                "project_configure_shared: target '${TARGET_NAME}' is not SHARED (TYPE=${_type})")
        endif()
    endblock()

    # Retained Linux layout: shared libraries and archives both live in lib/.
    project_set_output_directory(${TARGET_NAME} "${CMAKE_BINARY_DIR}/lib" LIBRARY ARCHIVE)

    # Runtime library discovery via $ORIGIN
    project_apply_origin_rpath(${TARGET_NAME})

    # Runtime dependency tracking for install tree scanning
    set_property(TARGET ${TARGET_NAME} APPEND PROPERTY 
        RUNTIME_DEPENDENCY_SET "library_deps"
    )

    # Apply project-wide settings
    project_attach_common_interfaces(${TARGET_NAME})
    # Shared libraries participate in normal link-time symbol resolution, so
    # keep strict undefined-symbol enforcement here. MODULE/plugin targets skip
    # this because their symbols may be satisfied only by the host at load time.
    target_link_libraries(${TARGET_NAME} PRIVATE
        $<TARGET_NAME_IF_EXISTS:project::strict_link>
    )
    project_apply_visibility_release(${TARGET_NAME})
    project_apply_no_semantic_interposition(${TARGET_NAME})
    project_apply_ide_layout(${TARGET_NAME})
endfunction()
