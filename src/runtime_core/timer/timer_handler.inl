#pragma once

inline bool runtime::TimerHandler::isValidTimerHandler() const noexcept
{
    return m_timerSlot != nullptr;
}

inline bool runtime::TimerHandler::isInvalidTimerHandler() const noexcept
{
    return m_timerSlot == nullptr;
}
