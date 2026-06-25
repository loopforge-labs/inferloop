# ============================================================================
# Interface Targets Definition
# ============================================================================
# Orchestrates creation of all project-wide INTERFACE library targets.
# These targets provide compile options, definitions, and link libraries
# that can be attached to any target via target_link_libraries().
#
# Created Interface Targets:
#   Core Categories (5):
#     - project::language    - C/C++ standard, compiler behavior
#     - project::warnings    - Warning flags, suppressions, -Werror
#     - project::hardening   - Security hardening (stack protector, FORTIFY, RELRO, sanitizers)
#     - project::platform    - Retained Linux runtime macros
#     - project::features    - Feature toggles and selected implementation macros
#
#   Opt-in policy targets (NOT in project::defaults):
#     - project::strict_link - -Wl,-z,defs for EXE/SHARED only (incompatible
#                              with MODULE/dlopen plugins).
#
#   Auxiliary Utilities (2):
#     - project::pal        - Retained Linux runtime system library linking
#     - project::defaults   - Aggregate target (links all above for convenience)

include_guard(GLOBAL)

include("${CMAKE_CURRENT_LIST_DIR}/interface_targets_definitions.cmake")

# ----------------------------------------------------------------------------
# project_define_interface_targets
# ----------------------------------------------------------------------------
# Creates all project-wide INTERFACE library targets.
#
# This function orchestrates the creation of interface targets by calling
# specialized definition functions for each category. Should be called once
# during project setup (typically in setup_global_options.cmake).
#
# Usage:
#   project_define_interface_targets()
#   # Then in target configurations:
#   target_link_libraries(mylib PRIVATE project::defaults)
#
# Note: The order of calls matters:
#   1. Core categories (language, warnings, hardening, platform, features)
#   2. Auxiliary utilities (pal, defaults) - depends on core categories
#
function(project_define_interface_targets)
    # Core interface categories (compiler flags & macros)
    project_define_interface_targets_language()    # C/C++ standard + compiler behavior
    project_define_interface_targets_warnings()    # Warning management (enable + suppress + werror)
    project_define_interface_targets_hardening()   # Security hardening knobs
    project_define_interface_targets_platform()    # Retained Linux runtime macros
    project_define_interface_targets_features()    # Feature toggles from presets

    # Opt-in policy targets - NOT linked from project::defaults; consumed
    # selectively by per-target-type helpers (configure_target_*.cmake).
    project_define_interface_targets_strict_link() # -Wl,-z,defs (EXE/SHARED only)

    # Auxiliary utilities (not categories themselves)
    project_define_interface_targets_pal()         # Retained Linux runtime system libraries
    project_define_interface_targets_defaults()    # Aggregate target for convenience

endfunction()
