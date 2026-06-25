# ============================================================================
# Executable Target Configuration
# ============================================================================
# High-level configuration wrapper for executable targets.
# Applies standard settings: output directories, interfaces, IDE layout.

include_guard(GLOBAL)

include(${CMAKE_CURRENT_LIST_DIR}/configure_target_common.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/link_feature_dependencies.cmake)

# ----------------------------------------------------------------------------
# _project_configure_executable_base
# ----------------------------------------------------------------------------
# Internal helper: Base configuration for all executables.
#
# Parameters:
#   TARGET_NAME - Executable target to configure
#
function(_project_configure_executable_base TARGET_NAME)
    # Output directory: bin/
    project_set_output_directory(${TARGET_NAME} "${CMAKE_BINARY_DIR}/bin" RUNTIME)

    # Runtime dependency tracking for install tree scanning
    set_property(TARGET ${TARGET_NAME} APPEND PROPERTY 
        RUNTIME_DEPENDENCY_SET "executable_deps"
    )

    # Position Independent Executable (PIE) for ASLR support.
    # Policy lives in PROJECT_EXECUTABLE_PIE (see setup_global_options.cmake);
    # mechanism is CMake's POSITION_INDEPENDENT_CODE, which the toolchain
    # translates to -fPIE at compile time and -pie at link time.
    set_property(TARGET ${TARGET_NAME} PROPERTY
        POSITION_INDEPENDENT_CODE ${PROJECT_EXECUTABLE_PIE})

    # OFF-path correction: modern Linux distros (Ubuntu/Debian-style) ship a
    # GCC built with --enable-default-pie, so PIE is the toolchain default.
    # CMake's POSITION_INDEPENDENT_CODE=OFF only *omits* -fPIE/-pie - it does
    # not countermand the driver default - leaving the binary silently PIE.
    # Pass -no-pie explicitly on GCC-compatible drivers so the switch is
    # actually honored.
    if(NOT PROJECT_EXECUTABLE_PIE)
        target_link_options(${TARGET_NAME} PRIVATE
            $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-no-pie>
        )
    endif()
    # Apply project-wide settings
    project_attach_common_interfaces(${TARGET_NAME})
    # Strict undefined-symbol enforcement (preset-gated). Lives outside
    # project::defaults so MODULE/plugin targets do not inherit it.
    target_link_libraries(${TARGET_NAME} PRIVATE
        $<TARGET_NAME_IF_EXISTS:project::strict_link>
    )
    project_link_feature_dependencies(${TARGET_NAME})
    project_apply_ide_layout(${TARGET_NAME})
endfunction()

# ----------------------------------------------------------------------------
# project_configure_executable
# ----------------------------------------------------------------------------
# Configures an executable target with project-wide standard settings:
#   - Output directory: ${CMAKE_BINARY_DIR}/bin
#   - Runtime dependency tracking for install tree
#   - Common interfaces (defaults, hardening)
#   - IDE layout (Visual Studio)
#
# Parameters:
#   TARGET_NAME - Executable target to configure
#
# Usage:
#   add_executable(myapp main.cpp)
#   project_configure_executable(myapp)
#
# Note: Executables do not need hidden symbol visibility (unlike libraries).
#
function(project_configure_executable TARGET_NAME)
    _project_configure_executable_base(${TARGET_NAME})
endfunction()
