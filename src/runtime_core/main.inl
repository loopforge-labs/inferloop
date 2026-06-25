// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/os/os_signal.h"
#include "runtime_core/os/os_last_error.h"
#include "runtime_core/log.h"
#include <typeinfo>

/**
 * @brief Application entry point template function
 *
 * Provides unified application lifecycle management: initialization, execution, and cleanup.
 * Handles errors gracefully and ensures proper resource cleanup even in failure paths.
 *
 * @tparam APP_MNG_TYPE Application manager type that must implement:
 *   - static constexpr int kNodeType (node type identifier)
 *   - void setNodeType(int nodeType) noexcept
 *   - int Init(int argc, char* argv[])
 *   - void RunLoop() noexcept
 *   - int Exit() noexcept
 *
 * @param argc Argument count from main() (guaranteed >= 1 by C++ standard)
 * @param argv Argument vector from main() (argv[0] = program name, argv[argc] = nullptr)
 * @return 0 on success (app ran to completion), -1 on initialization failure
 *
 * @note Exit() failures are treated as warnings and don't affect return code
 * @note Signal handlers are initialized AFTER successful Init() to ensure safety
 */
template <typename APP_MNG_TYPE>
std::int32_t runtime::runtimeMain(std::int32_t argc, char* argv[]) noexcept
{
    try
    {
        // Validate command line arguments
        // Note: argc < 1 should never happen per C++ standard, but check anyway
        if (argc < 1 || argv == nullptr)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Invalid command line arguments: argc={}, argv={}",
                              argc, static_cast<void*>(argv));
            return -1;
        }

        // Validate program name (argv[0])
        if (argv[0] == nullptr || argv[0][0] == '\0')
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Invalid program name (argv[0] is null or empty)");
            return -1;
        }

        // Allocate application manager with RAII
        std::unique_ptr<APP_MNG_TYPE> appManager(new (std::nothrow) APP_MNG_TYPE());

        if (!appManager)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Critical: Failed to allocate application manager (likely out of memory)");
            RUNTIME_CORE_RUN_ERROR_LOG("Requested type: {}", typeid(APP_MNG_TYPE).name());
            return -1;
        }

        // Set node type before initialization
        appManager->setNodeType(APP_MNG_TYPE::kNodeType);

        // Initialize application
        if (appManager->Init(argc, argv))
        {
            RUNTIME_CORE_RUN_ERROR_LOG("Application manager initialization failed!");
            return -1;
        }

        // Initialize signal handlers for graceful shutdown
        // Note: Only call from main.inl (standalone apps). When integrated via sdk_comm_init.h,
        // the upper layer application handles signals, so SDK should NOT register handlers.
        if (runtime::socket::InitSigHandler() != 0)
        {
            RUNTIME_CORE_RUN_WARNING_LOG("Failed to initialize signal handlers");
            // Continue anyway - app may still function without graceful shutdown
        }

        // Initialization completed successfully
        RUNTIME_CORE_RUN_INFO_LOG("Application initialization completed, entering main loop");

        // Run the application main loop
        std::int32_t res = appManager->RunLoop();

        if (-1 == res)
        {
            appManager->setAppExited();
        }

        const std::int32_t exitCode = appManager->Exit();
        if (exitCode != 0)
        {
            RUNTIME_CORE_RUN_WARNING_LOG("Application cleanup encountered errors (exit code: {}), "
                                "but application ran successfully",
                                exitCode);
        }

        return 0; // Success: application ran to completion
    }
    catch (const std::bad_alloc& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Fatal: Out of memory exception in runtimeMain: {}", e.what());
        return -1;
    }
    catch (const std::exception& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Fatal: Unhandled exception in runtimeMain: {}", e.what());
        return -1;
    }
    catch (...)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Fatal: Unknown exception in runtimeMain");
        return -1;
    }
}
