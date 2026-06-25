// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/app_manager.h"
#include "common/ifl_inferloop_id_def.h"

class CIflServerAppManager final : public runtime::AppManager
{
public:
    static constexpr std::uint16_t kNodeType = INFERLOOP::SERVER_NODE_TYPE;

protected:
    std::int32_t OnInit() noexcept override;
    std::int32_t OnExit() noexcept override;
};
