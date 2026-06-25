set(_SERVER_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/ifl_server_appmanager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ifl_server_main.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ifl_server_service.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ifl_infer_scheduler.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ifl_cuda_engine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/kv_block_pool.cpp)

set(_SERVER_HEADERS
    ${CMAKE_CURRENT_SOURCE_DIR}/ifl_server_appmanager.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ifl_server_service.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ifl_infer_scheduler.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ifl_cuda_engine.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ifl_llm_backend.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ifl_active_backend.h
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/hw_ops.h
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/weight_layout.h
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/kv_block_pool.h
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/kernels/rms_norm.cuh
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/kernels/rope_embedding.cuh
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/kernels/swiglu.cuh
    ${CMAKE_CURRENT_SOURCE_DIR}/engine/kernels/gather.cuh)

set(_SERVER_COMPILE_DEFINITIONS)
set(_SERVER_LINK_LIBRARIES runtime_core inferloop_comm)
set(_SERVER_INCLUDE_DIRS
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/inferloop
    ${PROJECT_SOURCE_DIR}/src/inferloop/server)

# ---------------------------------------------------------------------------
# Backend options (mutually exclusive).
# ---------------------------------------------------------------------------
option(INFERLOOP_USE_CUDA_ENGINE
    "Self-developed CUDA engine (FlashInfer+cuBLAS) — NVIDIA" OFF)
option(INFERLOOP_USE_ASCEND
    "Self-developed Ascend engine (CANN BLAS+AttnOp) — Huawei 信创" OFF)
option(INFERLOOP_USE_DCU
    "Self-developed DCU engine (rocBLAS+FlashAttn2-HIP) — Hygon 信创" OFF)

set(_INFERLOOP_BACKENDS_SELECTED 0)
foreach(_b INFERLOOP_USE_CUDA_ENGINE INFERLOOP_USE_ASCEND INFERLOOP_USE_DCU)
    if(${_b})
        math(EXPR _INFERLOOP_BACKENDS_SELECTED "${_INFERLOOP_BACKENDS_SELECTED}+1")
    endif()
endforeach()
if(_INFERLOOP_BACKENDS_SELECTED GREATER 1)
    message(FATAL_ERROR
        "At most one of INFERLOOP_USE_CUDA_ENGINE / INFERLOOP_USE_ASCEND / "
        "INFERLOOP_USE_DCU may be ON at a time.")
endif()

set(INFERLOOP_ASCEND_ROOT "/usr/local/Ascend" CACHE PATH
    "Ascend CANN toolkit root (headers + libascendcl)")
set(INFERLOOP_CANN_ON_GPU_ROOT "" CACHE PATH
    "cann-on-gpu install root for Ascend functional testing on NVIDIA hardware")
set(INFERLOOP_ENABLE_ASCEND_RUNTIME FALSE)

if(INFERLOOP_USE_ASCEND)
    if(INFERLOOP_CANN_ON_GPU_ROOT
       AND EXISTS "${INFERLOOP_CANN_ON_GPU_ROOT}/include/acl/acl.h")
        set(INFERLOOP_ENABLE_ASCEND_RUNTIME TRUE)
        set(INFERLOOP_ASCEND_VIA_CANN_ON_GPU TRUE)
    elseif(EXISTS "${INFERLOOP_ASCEND_ROOT}/ascend-toolkit/latest/include/acl/acl.h")
        set(INFERLOOP_ENABLE_ASCEND_RUNTIME TRUE)
        set(INFERLOOP_ASCEND_VIA_CANN_ON_GPU FALSE)
    endif()
endif()

if(INFERLOOP_USE_CUDA_ENGINE)
    list(APPEND _SERVER_COMPILE_DEFINITIONS INFERLOOP_USE_CUDA_ENGINE=1)
    message(STATUS "InferLoop: active backend = CIflInferEngine<CudaOps>   (NVIDIA)")
elseif(INFERLOOP_USE_ASCEND)
    list(APPEND _SERVER_COMPILE_DEFINITIONS INFERLOOP_USE_ASCEND_BACKEND=1)
    message(STATUS "InferLoop: active backend = CIflInferEngine<AscendOps> (Huawei 昇腾)")
elseif(INFERLOOP_USE_DCU)
    list(APPEND _SERVER_COMPILE_DEFINITIONS INFERLOOP_USE_DCU_BACKEND=1)
    message(STATUS "InferLoop: active backend = CIflInferEngine<DcuOps>    (Hygon DCU)")
else()
    message(STATUS "InferLoop: active backend = CIflInferEngine<CudaOps> (mock/stub mode)")
endif()

if(INFERLOOP_USE_CUDA_ENGINE)
    find_package(CUDAToolkit REQUIRED)
    enable_language(CUDA)
    list(APPEND _SERVER_LINK_LIBRARIES CUDA::cudart CUDA::cublas)
    list(APPEND _SERVER_COMPILE_DEFINITIONS INFERLOOP_HAS_CUDA_RUNTIME=1)
    set(INFERLOOP_FLASHINFER_INCLUDE_DIR
        "${PROJECT_SOURCE_DIR}/src/3rd/flashinfer/include" CACHE PATH
        "FlashInfer include directory (header-only)")
    if(EXISTS "${INFERLOOP_FLASHINFER_INCLUDE_DIR}/flashinfer/attention/handler.cuh")
        list(APPEND _SERVER_INCLUDE_DIRS "${INFERLOOP_FLASHINFER_INCLUDE_DIR}")
        list(APPEND _SERVER_COMPILE_DEFINITIONS INFERLOOP_HAS_FLASHINFER=1)
        message(STATUS "InferLoop: FlashInfer found at ${INFERLOOP_FLASHINFER_INCLUDE_DIR}")
    else()
        message(STATUS "InferLoop: FlashInfer not found — paged attn fallback")
    endif()
    message(STATUS "InferLoop: CUDA ${CUDAToolkit_VERSION} — real GPU inference enabled")
else()
    message(STATUS "InferLoop: CUDA engine disabled — CudaOps uses inline stubs (mock mode)")
endif()

if(INFERLOOP_ENABLE_ASCEND_RUNTIME)
    if(INFERLOOP_ASCEND_VIA_CANN_ON_GPU)
        list(APPEND _SERVER_INCLUDE_DIRS "${INFERLOOP_CANN_ON_GPU_ROOT}/include")
        find_library(INFERLOOP_ASCENDCL_LIB NAMES libascendcl.so ascendcl
            PATHS "${INFERLOOP_CANN_ON_GPU_ROOT}/lib64" "${INFERLOOP_CANN_ON_GPU_ROOT}/lib"
            NO_DEFAULT_PATH)
        if(NOT INFERLOOP_ASCENDCL_LIB)
            set(INFERLOOP_ASCENDCL_LIB "ascendcl")
        endif()
        list(APPEND _SERVER_LINK_LIBRARIES ${INFERLOOP_ASCENDCL_LIB})
        list(APPEND _SERVER_COMPILE_DEFINITIONS
            INFERLOOP_HAS_ASCEND_RUNTIME=1 INFERLOOP_ASCEND_VIA_CANN_ON_GPU=1)
    else()
        set(_CANN_LATEST "${INFERLOOP_ASCEND_ROOT}/ascend-toolkit/latest")
        list(APPEND _SERVER_INCLUDE_DIRS "${_CANN_LATEST}/include")
        find_library(INFERLOOP_ASCENDCL_LIB NAMES libascendcl.so ascendcl
            PATHS "${_CANN_LATEST}/lib64" "${_CANN_LATEST}/lib" NO_DEFAULT_PATH)
        if(NOT INFERLOOP_ASCENDCL_LIB)
            set(INFERLOOP_ASCENDCL_LIB "ascendcl")
        endif()
        list(APPEND _SERVER_LINK_LIBRARIES ${INFERLOOP_ASCENDCL_LIB})
        list(APPEND _SERVER_COMPILE_DEFINITIONS INFERLOOP_HAS_ASCEND_RUNTIME=1)
    endif()
endif()

# ---------------------------------------------------------------------------
# Single executable — all service sources compiled directly in (no plugin).
# ---------------------------------------------------------------------------
add_executable(inferloop_server ${_SERVER_SOURCES})
project_configure_executable(inferloop_server)

target_sources(inferloop_server
    PRIVATE FILE_SET inferloop_server_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/src/inferloop"
    FILES ${_SERVER_HEADERS})

target_include_directories(inferloop_server PRIVATE ${_SERVER_INCLUDE_DIRS})

if(_SERVER_COMPILE_DEFINITIONS)
    target_compile_definitions(inferloop_server PRIVATE ${_SERVER_COMPILE_DEFINITIONS})
endif()

target_link_libraries(inferloop_server PRIVATE ${_SERVER_LINK_LIBRARIES})
inferloop_link_yaml_cpp(inferloop_server)

install(TARGETS inferloop_server RUNTIME DESTINATION bin)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/ifl_server.yaml DESTINATION conf OPTIONAL)

# Static support library for unit tests (EXCLUDE_FROM_ALL).
add_library(ifl_server_test_support STATIC EXCLUDE_FROM_ALL ${_SERVER_SOURCES})
target_sources(ifl_server_test_support
    PRIVATE FILE_SET ifl_server_test_support_headers
    TYPE HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/src/inferloop"
    FILES ${_SERVER_HEADERS})
target_include_directories(ifl_server_test_support PRIVATE ${_SERVER_INCLUDE_DIRS})
if(_SERVER_COMPILE_DEFINITIONS)
    target_compile_definitions(ifl_server_test_support PRIVATE ${_SERVER_COMPILE_DEFINITIONS})
endif()
target_link_libraries(ifl_server_test_support PRIVATE ${_SERVER_LINK_LIBRARIES})
inferloop_link_yaml_cpp(ifl_server_test_support)
project_configure_static(ifl_server_test_support)
