// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "runtime_core/export.h"
#include "runtime_core/os/os_def.h"

namespace runtime::socket
{
    class RUNTIME_CORE_EXPORT SocketView
    {
    public:
        SocketView() noexcept;
        explicit SocketView(handle_type handle) noexcept;

        [[nodiscard]] handle_type getHandle() const noexcept;
        [[nodiscard]] handle_type nativeHandle() const noexcept;
        [[nodiscard]] bool isValid() const noexcept;
        explicit operator bool() const noexcept;

    private:
        handle_type m_handle{RUNTIME_CORE_INVALID_HANDLE};
    };
}
