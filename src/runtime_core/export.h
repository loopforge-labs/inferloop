// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

/**
 * @file export.h
 * @brief Define symbol visibility macros for the retained Linux runtime
 *
 * Usage:
 * 1. Define DECLARE_RUNTIME_CORE_EXPORT macro when building the library
 * 2. Add RUNTIME_CORE_EXPORT modifier before classes/functions that need to be exported
 * 3. Use RUNTIME_CORE_C_EXPORT for C functions to ensure proper linkage
 *
 * @version 1.1
 * @date 2023-06-01
 */

// clang-format off
#if defined(__GNUC__) || defined(__clang__)
    #ifdef DECLARE_RUNTIME_CORE_EXPORT
        #define RUNTIME_CORE_EXPORT __attribute__((visibility("default")))
    #else
        #define RUNTIME_CORE_EXPORT
    #endif
    #define RUNTIME_CORE_LOCAL __attribute__((visibility("hidden")))

    #ifdef DECLARE_RUNTIME_CORE_EXPORT
        #define RUNTIME_CORE_C_EXPORT extern "C" __attribute__((visibility("default")))
    #else
        #define RUNTIME_CORE_C_EXPORT extern "C"
    #endif
#else
    #define RUNTIME_CORE_EXPORT
    #define RUNTIME_CORE_C_EXPORT extern "C"
    #define RUNTIME_CORE_LOCAL
#endif
// clang-format on

/**
 * Usage examples:
 *
 * class RUNTIME_CORE_EXPORT MyClass {
 *     // Class members and methods will be exported
 * };
 *
 * RUNTIME_CORE_EXPORT void myFunction() noexcept;  // Function will be exported
 *
 * RUNTIME_CORE_C_EXPORT int myCFunction();  // C function will be exported with C linkage
 */
