// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>
#include <string_view>

namespace runtime
{
    /**
     * @brief Get human-readable name for runtime system message type
     * @param msgType Message type value
     * @return String view of message type name, or "UNKNOWN_MSG_TYPE" if not found
     * @note Returns symbolic name for system messages, "USER_DEFINED_MSG" for user messages
     */
    [[nodiscard]]
    std::string_view getMsgTypeName(std::uint16_t msgType) noexcept;

} // namespace runtime
