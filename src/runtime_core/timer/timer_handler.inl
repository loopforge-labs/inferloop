// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

inline bool runtime::TimerHandler::isValidTimerHandler() const noexcept
{
    return m_timerSlot != nullptr;
}

inline bool runtime::TimerHandler::isInvalidTimerHandler() const noexcept
{
    return m_timerSlot == nullptr;
}
