// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once // Keep this one

#include <cstddef>
#include <cstdint>

/**
 * @brief Legacy macro for string literal length (use runtime::StrLen instead).
 * @deprecated Prefer runtime::StrLen() for type safety.
 * @note Excludes the null terminator.
 */
#ifndef RUNTIME_CORE_STR_LEN
#define RUNTIME_CORE_STR_LEN(STR) ((sizeof(STR)) - 1)
#endif

/**
 * @brief Provides a string and its length for function arguments.
 * @note For modern code, prefer: func(str, runtime::StrLen(str))
 */
#ifndef RUNTIME_CORE_STR_PARAM
#define RUNTIME_CORE_STR_PARAM(STR) (STR), RUNTIME_CORE_STR_LEN(STR)
#endif

/**
 * @brief Forward call check: immediately returns error if the return value is -1.
 * @note Wraps function calls that return -1 on error.
 */
#ifndef RUNTIME_CORE_FWD_CALL
#define RUNTIME_CORE_FWD_CALL(FunctionCall)              \
    do                                          \
    {                                           \
        if (RUNTIME_CORE_UNLIKELY(-1 == (FunctionCall))) \
        {                                       \
            return -1;                          \
        }                                       \
    } while (0)
#endif

/**
 * @brief Branch prediction optimization macro, hinting to the compiler that the condition is likely true.
 * @note Use this only on performance-critical paths.
 */
#ifndef RUNTIME_CORE_LIKELY
#if defined(__GNUC__) || defined(__clang__)
#define RUNTIME_CORE_LIKELY(X) __builtin_expect(!!(X), 1)
#define RUNTIME_CORE_UNLIKELY(X) __builtin_expect(!!(X), 0)
#else
#define RUNTIME_CORE_LIKELY(X) (X)
#define RUNTIME_CORE_UNLIKELY(X) (X)
#endif
#endif

// C++20 branch prediction attributes (statement-level)
#ifndef RUNTIME_CORE_LIKELY_ATTR
#if CPP_STANDARD >= 20
#define RUNTIME_CORE_LIKELY_ATTR [[likely]]
#define RUNTIME_CORE_UNLIKELY_ATTR [[unlikely]]
#else
#define RUNTIME_CORE_LIKELY_ATTR
#define RUNTIME_CORE_UNLIKELY_ATTR
#endif
#endif

#ifndef ATTR_HOT
#define ATTR_HOT
#define ATTR_COLD
#endif

/**
 * @brief Portable force-inline attribute.
 *        Use to force inlining of a function across translation units when the
 *        compiler's heuristics underestimate the benefit (typical case: tiny
 *        codec / accessor helpers on a hot path).
 *
 * Usage:
 *        RUNTIME_CORE_FORCE_INLINE inline T foo(...) noexcept { ... }
 *
 *        Always pair with the C++ `inline` keyword so the function still has
 *        weak linkage in headers / templates; RUNTIME_CORE_FORCE_INLINE only adds the
 *        compiler-specific attribute, it is not a substitute for `inline`.
 */
#ifndef RUNTIME_CORE_FORCE_INLINE
#if defined(__GNUC__) || defined(__clang__)
#define RUNTIME_CORE_FORCE_INLINE [[gnu::always_inline]]
#else
#define RUNTIME_CORE_FORCE_INLINE
#endif
#endif

#ifndef ALIGN_64_BYTES
#define ALIGN_64_BYTES __attribute__((aligned(64)))
#endif

namespace runtime
{
    enum class EXIT_TASK_PARAM : std::int32_t
    {
        kStopTask = 0,
        kExitTask
    };

    enum class RES_TYPE : std::int32_t
    {
        kTaskType,
        kServiceType
    };

    /**
     * @brief System message types for runtime framework.
     * @note Strong typed enum to prevent implicit conversions and naming conflicts.
     */
    enum class MSG_TYPE : std::uint16_t
    {
        kNull = 0x0000U,

        kServiceStop = 0x0001U,
        kServiceExit = 0x0002U,
        kAcceptControlRequest = 0x0005U,
        kDispatcherInfoChange = 0x0007U,
        kGarbageReclaim = 0x0009U,
        kWriteLog = 0x000CU,

        // Base offset for user-defined message types.
        kUserMsgBase = 0x0016U
    };

    // Special node/service IDs
    constexpr std::uint16_t kInvalidId = 0X0000U;   // Invalid/uninitialized ID
    constexpr std::uint16_t kBroadcastId = 0XFFFFU; // Broadcast to all nodes/services

    enum RUNTIME_CORE_SVC_TYPE : std::uint16_t
    {
        kInvalidType = 0X0000U,
        kContainerType = 0X0001U,
        kAcceptorContainerType = 0X0002U,
        kDispatcherContainerType = 0X0003U,
        kLogType = 0X000AU,
        kWriteLogType = 0X000DU,

        // Preserve the user task base after pruning dead historical service types.
        kUserTaskTypeBase = 0X000FU
    };

    enum class PROT_TYPE : std::uint8_t
    {
        kTcp = 0,
        kUdp,
        kUnixDomain,
        kUnknown
    };

    /**
    * @brief Type-safe compile-time string length calculation.
    * @note Only accepts string literals or char arrays, rejects pointers at compile time.
    */
    template <std::size_t N>
    constexpr std::size_t StrLen(const char (&)[N]) noexcept
    {
        return N - 1;
    }

} // namespace runtime

// HTTP protocol internal message types (added for ported HTTP layer)
namespace runtime
{
    namespace http_msg_types
    {
        constexpr std::uint16_t EN_ACCEPT_NEW_HTTP_REQUEST_MSG =
            static_cast<std::uint16_t>(MSG_TYPE::kUserMsgBase) + 0x0100U;
        constexpr std::uint16_t EN_ACCEPT_NEW_HTTPS_REQUEST_MSG =
            static_cast<std::uint16_t>(MSG_TYPE::kUserMsgBase) + 0x0101U;
        constexpr std::uint16_t EN_REGISTER_SERVER_HTTP_SERVICE_MSG =
            static_cast<std::uint16_t>(MSG_TYPE::kUserMsgBase) + 0x0102U;
    }
    // Service type IDs for the HTTP dispatcher framework
    constexpr std::uint16_t EN_SERVICE_CONTAINER_TYPE   = kContainerType;
    constexpr std::uint16_t EN_SERVER_HTTP_DISPATCHER_TYPE =
        static_cast<std::uint16_t>(kUserTaskTypeBase) + 0x10U;
} // namespace runtime
