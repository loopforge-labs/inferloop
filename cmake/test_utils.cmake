# ============================================================================
# Test Registration Utilities
# ============================================================================
# Unified test registration helper for CTest integration.
#
# Provides simplified API for registering tests with common configurations
# (timeout, labels, dependencies).

include_guard(GLOBAL)

# ----------------------------------------------------------------------------
# inferloop_add_test
# ----------------------------------------------------------------------------
# Registers a test with CTest using a target executable.
#
# This function simplifies test registration by:
#   - Auto-generating test name from target name
#   - Setting default timeout (300 seconds)
#   - Supporting test labels for filtering (ctest -L <label>)
#   - Supporting test dependencies (execution order)
#   - Respecting BUILD_TESTING flag from include(CTest)
#
# Parameters (Named Arguments):
#   TARGET (REQUIRED)    - Test executable target name
#   NAME (optional)      - Test name (defaults to target name)
#   TIMEOUT (optional)   - Timeout in seconds (default: 300)
#   LABELS (optional)    - List of labels for test filtering
#   DEPENDS (optional)   - List of test names this test depends on
#
# Usage:
#   add_executable(mytest test_main.cpp)
#   
#   # Basic usage
#   inferloop_add_test(TARGET mytest)
#   
#   # With custom name and timeout
#   inferloop_add_test(
#       TARGET mytest
#       NAME "MyCustomTest"
#       TIMEOUT 120
#   )
#   
#   # With labels and dependencies
#   inferloop_add_test(
#       TARGET integration_test
#       LABELS "integration;slow"
#       DEPENDS "unit_test"
#       TIMEOUT 600
#   )
#
# Running Tests:
#   ctest                              # Run all tests
#   ctest -L unit                      # Run tests with "unit" label
#   ctest -R MyCustomTest              # Run specific test by name
#   ctest --timeout 60                 # Override timeout
#
function(inferloop_add_test)
    # BUILD_TESTING is normally created by include(CTest). If a caller includes
    # this helper directly without CTest, quietly skip registration.
    if(NOT DEFINED BUILD_TESTING)
        message(VERBOSE "inferloop_add_test(): BUILD_TESTING is undefined; include(CTest) before registering tests")
        return()
    endif()

    # Skip if testing is disabled
    if(NOT BUILD_TESTING)
        return()
    endif()

    # Parse arguments
    set(oneValueArgs NAME TARGET TIMEOUT)
    set(multiValueArgs LABELS DEPENDS)
    cmake_parse_arguments(WORKSHOP_TEST "" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    # Validate required arguments
    if(NOT WORKSHOP_TEST_TARGET)
        message(FATAL_ERROR "inferloop_add_test(): TARGET argument is required")
    endif()

    # Set defaults
    if(NOT WORKSHOP_TEST_NAME)
        set(WORKSHOP_TEST_NAME "${WORKSHOP_TEST_TARGET}")
    endif()
    
    if(NOT WORKSHOP_TEST_TIMEOUT)
        set(WORKSHOP_TEST_TIMEOUT 300)
    endif()

    # Register test with CTest
    add_test(NAME ${WORKSHOP_TEST_NAME} COMMAND $<TARGET_FILE:${WORKSHOP_TEST_TARGET}>)

    # Set test properties
    set_tests_properties(${WORKSHOP_TEST_NAME} PROPERTIES TIMEOUT ${WORKSHOP_TEST_TIMEOUT})
    
    if(WORKSHOP_TEST_LABELS)
        set_tests_properties(${WORKSHOP_TEST_NAME} PROPERTIES LABELS "${WORKSHOP_TEST_LABELS}")
    endif()
    
    if(WORKSHOP_TEST_DEPENDS)
        set_tests_properties(${WORKSHOP_TEST_NAME} PROPERTIES DEPENDS "${WORKSHOP_TEST_DEPENDS}")
    endif()
endfunction()
