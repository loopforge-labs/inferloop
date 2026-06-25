// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <algorithm>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include "runtime_core/container/runtime_string.h"
#include "runtime_core/container/runtime_string_view.h"

namespace runtime::test
{
    class RuntimeStringTestBase : public ::testing::Test
    {
    protected:
        static std::size_t InlineCapacity()
        {
            static const std::size_t kInlineCapacity = []() -> std::size_t
            {
                for (std::size_t len = 0; len < 256; ++len)
                {
                    const RuntimeString candidate(std::string(len, 'x'));
                    if (candidate.isUsingHeap())
                    {
                        return len == 0 ? 0 : (len - 1);
                    }
                }

                return 0;
            }();

            return kInlineCapacity;
        }

        static RuntimeString MakeInlineString(std::string_view content = "short")
        {
            const std::size_t inlineCapacity = InlineCapacity();
            std::string value(content);
            if (inlineCapacity > 0 && value.size() > inlineCapacity)
            {
                value.resize(inlineCapacity);
            }
            return RuntimeString(value);
        }

        static RuntimeString MakeHeapString(std::string_view prefix = "heap")
        {
            const std::size_t inlineCapacity = InlineCapacity();
            const std::size_t targetSize = std::max<std::size_t>(inlineCapacity + 8, prefix.size() + 8);
            std::string value(prefix);
            value.resize(targetSize, 'x');
            return RuntimeString(value);
        }
    };
} // namespace runtime::test
