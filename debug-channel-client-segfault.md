# [OPEN] channel-client-segfault

## Context
- Symptom: `./mk.sh -d -t` exits with `runtime_core.unit` segmentation fault after the latest `ChannelClientService` high-value branch tests were added.
- Scope: suspected to be limited to the newly added `ChannelClientService` tests.
- Status: collecting runtime evidence before applying any logic fix.

## Hypotheses
1. Calling `OnExit()` manually inside a test leaves the service object in a destructed-like state, and the normal object teardown later hits a second cleanup path.
2. `OnClientNetworkError()` schedules reconnect timers into a timer wheel state that is safe for normal runtime but unsafe for the ad hoc test setup.
3. A reconnect timer handler survives longer than expected and gets deleted twice through mixed explicit cleanup and object teardown.
4. A `ChannelClientService` cleanup path touches reactor/message/timer members that were never initialized by `Init()`, and one of those base components is not null-safe in this test shape.
5. The crash is caused by the new tests sharing static counters/objects in a way that masks a use-after-free until the full test binary exits.

## Evidence Plan
- Reproduce the failing test case in isolation.
- Narrow the crash to a specific test.
- Collect a native stack trace for the crashing path.
- Apply the smallest test-only fix once one hypothesis is confirmed.

## Evidence
- Isolated reproduction with `--gtest_filter=ChannelClientServiceTest.*` narrows the crash to `OnClientNetworkErrorSchedulesReconnectTimerAndReleasesHandler`.
- Native run with `gdb -batch -ex run -ex bt` shows the crash happens after `channel_client_service.inl` logs `HandleException` and after `epoll_reactor.cpp` logs `Invalid fd`.
- This rejects the "simple map erase/delete" hypotheses and supports the cleanup-chain hypotheses: the test was manually calling `OnExit()` on a service object that was never fully initialized through `Init()`.

## Minimal Fix
- Do not call `OnExit()` from these tests.
- Clean up reconnect timer handlers directly in the test via explicit deletion and map clear, keeping the assertions on `OnClientNetworkError()` behavior itself.
