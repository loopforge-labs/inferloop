// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cassert>
#include <cstdlib>

// Debug-only assertions: compiled out when NDEBUG is defined
#if !defined(NDEBUG)

// Basic assertion (prints failed expression, file and line)
#define RUNTIME_CORE_ASSERT(EXPR) assert((EXPR) && #EXPR)

// Assertion with custom message (MSG should be a string literal or const char*)
#define RUNTIME_CORE_ASSERT_MSG(EXPR, MSG) assert((EXPR) && (MSG))
#else
#define RUNTIME_CORE_ASSERT(EXPR) ((void)0)
#define RUNTIME_CORE_ASSERT_MSG(EXPR, MSG) ((void)0)
#endif

// Verify: always evaluates EXPR (keeps side effects in release); asserts in debug
#if !defined(NDEBUG)
#define RUNTIME_CORE_VERIFY(EXPR) RUNTIME_CORE_ASSERT(EXPR)
#else
#define RUNTIME_CORE_VERIFY(EXPR) ((void)(EXPR))
#endif

// Unreachable code marker: asserts in debug, gives compiler a hint in release
#if defined(__GNUC__) || defined(__clang__)
#define RUNTIME_CORE_UNREACHABLE() do { RUNTIME_CORE_ASSERT_MSG(false, "Unreachable code"); __builtin_unreachable(); } while (0)
#else
#define RUNTIME_CORE_UNREACHABLE() do { RUNTIME_CORE_ASSERT_MSG(false, "Unreachable code"); std::abort(); } while (0)
#endif

// Compile code only in debug builds; compiles to no-op in release
#if !defined(NDEBUG)
#define RUNTIME_CORE_DEBUG_ONLY(EXPR) do { (void)(EXPR); } while (0)
#else
#define RUNTIME_CORE_DEBUG_ONLY(EXPR) ((void)0)
#endif
