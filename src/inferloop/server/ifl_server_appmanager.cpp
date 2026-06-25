// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "ifl_server_appmanager.h"

#include "runtime_core/configure/configure.h"
#include "runtime_core/dispatcher/dispatcher_center.h"
#include "runtime_core/log.h"

#include "ifl_infer_scheduler.h"
#include "ifl_server_service.h"

namespace
{
    struct CDeployCfg
    {
        CFG_BIND_ATTR(gpu_count)
        std::int32_t gpu_count{1};
    };
} // namespace

std::int32_t CIflServerAppManager::OnInit() noexcept
{
    if (runtime::AppManager::OnInit() != 0)
    {
        return -1;
    }

    CDeployCfg cfg;
    (void)runtime::Config::getProfileNode("inferloop_deploy", cfg);
    const std::uint16_t gpuCount = (cfg.gpu_count > 0)
                                       ? static_cast<std::uint16_t>(cfg.gpu_count)
                                       : 1;

    for (std::uint16_t i = 1; i <= gpuCount; ++i)
    {
        auto* pCuda = new (std::nothrow) CIflInferScheduler;
        if (!pCuda)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("[server-app] alloc CUDA reactor {} failed", i);
            return -1;
        }
        if (runtime::DispatcherCenter::Instance().RegisterTask(
                pCuda, CIflInferScheduler::EN_SERVICE_TYPE, i, true) != 0)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("[server-app] register CUDA reactor {} failed", i);
            delete pCuda;
            return -1;
        }

        auto* pNet = new (std::nothrow) CIflServerService;
        if (!pNet)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("[server-app] alloc network reactor {} failed", i);
            return -1;
        }
        if (runtime::DispatcherCenter::Instance().RegisterTask(
                pNet, CIflServerService::EN_SERVICE_TYPE, i, true) != 0)
        {
            RUNTIME_CORE_RUN_ERROR_LOG("[server-app] register network reactor {} failed", i);
            delete pNet;
            return -1;
        }

        RUNTIME_CORE_RUN_INFO_LOG("[server-app] pair {}: net(type={}) <-> cuda(type={})",
                                  i,
                                  static_cast<unsigned>(CIflServerService::EN_SERVICE_TYPE),
                                  static_cast<unsigned>(CIflInferScheduler::EN_SERVICE_TYPE));
    }

    RUNTIME_CORE_RUN_INFO_LOG("[server-app] {} net+cuda reactor pair(s) registered", gpuCount);
    return 0;
}

std::int32_t CIflServerAppManager::OnExit() noexcept
{
    return runtime::AppManager::OnExit();
}
