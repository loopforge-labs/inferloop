# ============================================================================
# Imported Target Definition Helper
# ============================================================================
# Creates IMPORTED targets from resolved library paths.
# Used by dependency discovery functions to wrap system libraries.

include_guard(GLOBAL)

# ----------------------------------------------------------------------------
# project_define_imported_from_library
# ----------------------------------------------------------------------------
# Creates an IMPORTED UNKNOWN library target from a library file path.
#
# Parameters:
#   target_name - Name for the IMPORTED target (e.g., Foo::Bar)
#   lib_path    - Absolute path to the link-time library artifact:
#                   - Retained runtime: static archive (.a) or shared library (.so)
#   [include_dirs...] - Optional: Include directories for INTERFACE_INCLUDE_DIRECTORIES
#
# Usage:
#   project_define_imported_from_library(MyLib::MyLib "/usr/lib/libmylib.so" "/usr/include")
#   target_link_libraries(myapp PRIVATE MyLib::MyLib)
#
# Contract:
#   - lib_path must be a non-empty, absolute, existing path.
#   - On repeat invocation with the same target_name, lib_path must match the
#     prior registration; mismatched re-registration is a hard error
#     (silently letting the first caller win would hide a real config bug).
#
function(project_define_imported_from_library target_name lib_path)
    # Validate lib_path early so re-registration check below can rely on a
    # well-formed path.
    if(NOT lib_path)
        message(FATAL_ERROR
            "project_define_imported_from_library(${target_name}): lib_path is empty")
    endif()
    if(NOT IS_ABSOLUTE "${lib_path}")
        message(FATAL_ERROR
            "project_define_imported_from_library(${target_name}): lib_path must be absolute, got: ${lib_path}")
    endif()
    if(NOT EXISTS "${lib_path}")
        message(FATAL_ERROR
            "project_define_imported_from_library(${target_name}): lib_path does not exist: ${lib_path}")
    endif()

    # Idempotent re-registration: same path -> silent no-op, different path
    # -> hard error (a name collision across callers is a config bug).
    if(TARGET ${target_name})
        get_target_property(_existing_loc ${target_name} IMPORTED_LOCATION)
        if(NOT "${_existing_loc}" STREQUAL "${lib_path}")
            message(FATAL_ERROR
                "project_define_imported_from_library(${target_name}): target already "
                "registered with a different IMPORTED_LOCATION.\n"
                "  previous: ${_existing_loc}\n"
                "  new:      ${lib_path}")
        endif()
        return()
    endif()

    add_library(${target_name} UNKNOWN IMPORTED)

    # Set properties (consolidated)
    if(ARGC GREATER 2)
        list(SUBLIST ARGV 2 -1 _include_dirs)
        list(FILTER _include_dirs EXCLUDE REGEX "^$")
        if(_include_dirs)
            set_target_properties(${target_name} PROPERTIES
                IMPORTED_LOCATION "${lib_path}"
                INTERFACE_INCLUDE_DIRECTORIES "${_include_dirs}"
            )
        else()
            set_target_properties(${target_name} PROPERTIES
                IMPORTED_LOCATION "${lib_path}"
            )
        endif()
    else()
        set_target_properties(${target_name} PROPERTIES
            IMPORTED_LOCATION "${lib_path}"
        )
    endif()
endfunction()
