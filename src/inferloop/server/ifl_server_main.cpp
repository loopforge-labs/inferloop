// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/main.h"

#include "ifl_server_appmanager.h"

int main()
{
    static char arg0[] = "inferloop_server";
    static char arg1[] = "-n";
    static char arg2[] = "1";

    char* argv[] = {arg0, arg1, arg2};
    constexpr int argc = std::size(argv);

    return runtime::runtimeMain<CIflServerAppManager>(argc, argv);
}
