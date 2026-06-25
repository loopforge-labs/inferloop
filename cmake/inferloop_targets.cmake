function(inferloop_link_yaml_cpp target)
    if(NOT TARGET yaml-cpp::yaml-cpp AND NOT TARGET yaml-cpp)
        find_package(yaml-cpp CONFIG REQUIRED)
    endif()

    if(TARGET yaml-cpp::yaml-cpp)
        target_link_libraries(${target} PRIVATE yaml-cpp::yaml-cpp)
    elseif(TARGET yaml-cpp)
        target_link_libraries(${target} PRIVATE yaml-cpp)
    else()
        message(FATAL_ERROR "yaml-cpp target not found after find_package")
    endif()
endfunction()

function(inferloop_add_service_library target component_subdir)
    set(options)
    set(oneValueArgs)
    set(multiValueArgs SOURCES HEADERS)
    cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(NOT ARG_SOURCES)
        message(FATAL_ERROR "inferloop_add_service_library(${target}) requires SOURCES")
    endif()

    add_library(${target} STATIC)

    if(ARG_HEADERS)
        set(header_set "${target}_headers")
        target_sources(${target}
            PRIVATE
                ${ARG_SOURCES}
            PRIVATE FILE_SET ${header_set}
            TYPE HEADERS
            BASE_DIRS "${INFERLOOP_ROOT}"
            FILES
                ${ARG_HEADERS})
    else()
        target_sources(${target} PRIVATE ${ARG_SOURCES})
    endif()

    target_include_directories(${target}
        PRIVATE
            ${INFERLOOP_ROOT}
            ${INFERLOOP_ROOT}/${component_subdir}
        PUBLIC
            ${INFERLOOP_ROOT}/${component_subdir})

    target_link_libraries(${target} PRIVATE runtime_core::runtime_core inferloop_comm)
    inferloop_link_yaml_cpp(${target})
    project_configure_static(${target})
endfunction()

function(inferloop_add_app_executable target component_subdir)
    set(options)
    set(oneValueArgs CONFIG_FILE SERVICE_TARGET)
    set(multiValueArgs SOURCES HEADERS)
    cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(NOT ARG_SOURCES)
        message(FATAL_ERROR "inferloop_add_app_executable(${target}) requires SOURCES")
    endif()

    add_executable(${target} ${ARG_SOURCES})
    project_configure_executable(${target})

    if(ARG_HEADERS)
        set(header_set "${target}_headers")
        target_sources(${target}
            PRIVATE FILE_SET ${header_set}
            TYPE HEADERS
            BASE_DIRS "${INFERLOOP_ROOT}"
            FILES
                ${ARG_HEADERS})
    endif()

    if(ARG_CONFIG_FILE)
        target_sources(${target} PRIVATE ${ARG_CONFIG_FILE})
    endif()

    target_include_directories(${target} PRIVATE
        ${INFERLOOP_ROOT}
        ${INFERLOOP_ROOT}/${component_subdir})

    target_link_libraries(${target} PRIVATE runtime_core::runtime_core inferloop_comm)

    if(ARG_SERVICE_TARGET AND NOT ENABLE_PLUGIN)
        target_link_libraries(${target} PRIVATE ${ARG_SERVICE_TARGET})
    endif()

    install(TARGETS ${target}
        RUNTIME DESTINATION bin
    )
    if(ARG_CONFIG_FILE)
        install(FILES ${ARG_CONFIG_FILE} DESTINATION conf OPTIONAL)
    endif()
endfunction()
