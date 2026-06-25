# Contributing

Thank you for your interest in contributing to InferLoop.

This repository contains both research artifacts and production-oriented
systems code. To keep contributions reviewable and maintainable, please
follow the guidelines below.

## Before You Start

- open a GitHub Issue or Discussion before starting large changes
- describe the motivation, expected behavior, and validation plan
- confirm whether the change affects runtime behavior, experiments, or paper artifacts

## Development Setup

Use the repository-provided environment setup and build flow:

```bash
source /path/to/inferloop/profile/profile.sh
./mk.sh -d
```

Run focused tests or the relevant smoke workflow before submitting changes.

## Scope Expectations

Good contributions usually have one of these shapes:

- bug fixes with a clear reproduction and validation path
- focused performance or correctness improvements
- targeted tests for meaningful regression coverage
- documentation updates that match the current codebase

Please avoid mixing unrelated refactors, formatting churn, and behavioral
changes in a single pull request.

## Coding Notes

- keep changes small and reviewable
- prefer consistent naming and style with surrounding code
- do not modify vendored third-party code under `src/3rd` unless explicitly required
- preserve existing licenses and copyright notices

## Tests

When applicable, include one or more of the following:

- unit tests under `src/tests`
- a focused build validation
- smoke or experiment reproduction steps for end-to-end changes

If you intentionally skip tests, explain why in the pull request.

## Commit and Pull Request Guidance

Please include:

- what changed
- why it changed
- how it was validated
- any known limitations or follow-up work

Link the relevant Issue or Discussion whenever possible.

## Security

For potential security-sensitive issues, please follow the guidance in
[SECURITY.md](SECURITY.md) instead of posting exploit details publicly.
