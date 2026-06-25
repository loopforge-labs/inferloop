// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/comm_def.h"

#include "runtime_core/app_manager.h"

namespace runtime
{
    template <typename APP_MNG_TYPE>
    [[nodiscard]] std::int32_t runtimeMain(std::int32_t argc, char* argv[]) noexcept;

    /**
     * @brief Simple AppManager with only kNodeType defined.
     *
     * Use when no custom OnInit/OnExit logic is needed.
     */
    template <std::uint16_t NODE_TYPE>
    class SimpleAppManager final : public AppManager
    {
    public:
        static constexpr std::uint16_t kNodeType = NODE_TYPE;
    };
}

#include "runtime_core/main.inl"

/**
 * @brief Convenience macro to define application entry point.
 * @param APP_MNG_TYPE The AppManager class type (must have kNodeType).
 *
 * Usage:
 *   #include "runtime_core/main.h"
 *   #include "my_app/my_appmanager.h"
 *   RUNTIME_CORE_DEFINE_MAIN(CMyAppManager)
 */
#define RUNTIME_CORE_DEFINE_MAIN(APP_MNG_TYPE)                               \
    int main(const int argc, char* argv[])                          \
    {                                                               \
        return runtime::runtimeMain<APP_MNG_TYPE>(argc, argv);              \
    }

/**
 * @brief Convenience macro for simple apps with no custom AppManager.
 * @param NODE_TYPE The node type constant (e.g., EXP::EXP_TRACKER_NODE_TYPE).
 *
 * Usage:
 *   #include "runtime_core/main.h"
 *   #include "common/exp_id_def.h"
 *   RUNTIME_CORE_DEFINE_MAIN_EX(EXP::EXP_TRACKER_NODE_TYPE)
 */
#define RUNTIME_CORE_DEFINE_MAIN_EX(NODE_TYPE)                                       \
    int main(const int argc, char* argv[])                                  \
    {                                                                       \
        return runtime::runtimeMain<runtime::SimpleAppManager<NODE_TYPE>>(argc, argv);     \
    }
