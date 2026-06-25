# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- Initial public release of InferLoop core engine.
- High-performance C++ LLM inference service with hardware-aware admission control.
- Agent-level credit-based backpressure and dynamic routing.
- Direct KV cache memory management integrated with the scheduler.
- Support for `vcpkg` dependency management.
- Local eviction cache mechanism for safe queue saturation without global re-queue.

### Changed
- Refactored project structure for open-source distribution.
- Standardized open-source licensing to AGPL-3.0-only.
- Replaced legacy internal paths and namespace references with `InferLoop`.

### Fixed
- Fixed memory segmentation faults during runtime failure cleanup.
- Fixed CMake dependency locks and boundary issues for external plugins.
