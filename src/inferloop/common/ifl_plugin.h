// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>

namespace INFERLOOP
{
    class IIflPlugin
    {
    public:
        virtual ~IIflPlugin() = default;

        virtual std::int32_t OnInit() noexcept = 0;
    };
} // namespace INFERLOOP

#if defined(_WIN32)
#if defined(DECLARE_PLUGIN_EXPORT)
#define IFL_PLUGIN_EXPORT __declspec(dllexport)
#else
#define IFL_PLUGIN_EXPORT __declspec(dllimport)
#endif
#else
#define IFL_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif
