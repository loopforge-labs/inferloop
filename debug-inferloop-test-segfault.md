# [OPEN] inferloop-test-segfault

## Symptom
- `./mk.sh -d -t` builds successfully, but `inferloop.unit` crashes with `SEGFAULT`.

## Scope
- Current suspect area is `src/tests/inferloop/server/server_service`.

## Hypotheses
- `DispatcherCenter` registration or cleanup in tests leaves a dangling task pointer.
- `CIflServerService` or `CIflInferScheduler` tests mutate private state in a way that violates destructor assumptions.
- A test reaches a runtime path that requires full service initialization but only uses partial manual setup.
- Test teardown triggers resource cleanup on objects that were never safely initialized.

## Plan
- Reproduce the crash with per-test filtering to isolate the failing case.
- Gather crash evidence from the failing test process.
- Apply the smallest possible test-side fix once the root cause is confirmed.
