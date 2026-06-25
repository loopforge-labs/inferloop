# ============================================================================
# Subdirectory Organization
# ============================================================================
# Configuration helpers are preloaded by `project_setup_global_options()`.
# This entrypoint only wires the retained build subtrees.
add_subdirectory(runtime_core)
add_subdirectory(inferloop)
