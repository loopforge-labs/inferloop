// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdlib>
#include <new>

#define RUNTIME_CORE_MALLOC(N_SIZE) std::malloc((N_SIZE))
#define RUNTIME_CORE_REALLOC(POINTER, N_SIZE) std::realloc((POINTER), (N_SIZE))
#define RUNTIME_CORE_CALLOC(NUM, SIZE) std::calloc((NUM), (SIZE))
#define RUNTIME_CORE_FREE(POINTER) std::free((POINTER))

#define RUNTIME_CORE_SIZE_MALLOC(N_SIZE) RUNTIME_CORE_MALLOC((N_SIZE))
#define RUNTIME_CORE_SIZE_REALLOC(POINTER, OLD_SIZE, NEW_SIZE) ((void)(OLD_SIZE), RUNTIME_CORE_REALLOC((POINTER), (NEW_SIZE)))
#define RUNTIME_CORE_SIZE_FREE(POINTER, N_SIZE) \
    do                                          \
    {                                           \
        RUNTIME_CORE_FREE((POINTER));           \
        (void)(N_SIZE);                         \
    } while (0)

#define RUNTIME_CORE_NEW(T, ...) new (std::nothrow) T(__VA_ARGS__)
#define RUNTIME_CORE_DELETE(POINTER) delete (POINTER)
#define RUNTIME_CORE_NEW_ARRAY(T, NUM) new (std::nothrow) T[(NUM)]
#define RUNTIME_CORE_DELETE_ARRAY(...) RUNTIME_CORE_DELETE_ARRAY_I(__VA_ARGS__)
#define RUNTIME_CORE_DELETE_ARRAY_I(POINTER, ...) delete[] (POINTER)

#define RUNTIME_CORE_ALLOCATE(T, ...) RUNTIME_CORE_NEW(T, __VA_ARGS__)
#define RUNTIME_CORE_DEALLOCATE(POINTER) RUNTIME_CORE_DELETE(POINTER)
#define RUNTIME_CORE_DYNAMIC_ALLOCATE(T, ...) RUNTIME_CORE_NEW(T, __VA_ARGS__)
#define RUNTIME_CORE_DYNAMIC_DEALLOCATE(POINTER) RUNTIME_CORE_DELETE(POINTER)
