# InferLoop Paper Directory

## Structure

```
papers/inferloop/
├── figures/          # Shared TikZ figures (both versions)
├── tables/           # Shared data tables (both versions)
├── preprint/         # TechRxiv/ArXiv preprint (C1+C2+C3)
│   └── main.tex     # No page limit, non-anonymous, includes C3 backend
└── socc2026/         # ACM SoCC 2026 submission (C1+C2)
    └── main.tex     # 12 pages + refs, ACM sigconf, anonymous
```

## Build

```bash
# Preprint
cd preprint && pdflatex main.tex && pdflatex main.tex

# SoCC 2026
cd socc2026 && pdflatex main.tex && pdflatex main.tex
```

## Versions

### Preprint (TechRxiv)
- **Target**: TechRxiv (no endorsement needed), also submit to arXiv if endorser found
- **Contributions**: C1 (GPU-aware Agent) + C2 (Server eviction optimization) + C3 (Multi-backend C++ integration)
- **Format**: 11pt two-column, no page limit
- **Use**: 信创宣传, technical reference, industry audience

### SoCC 2026 (ACM Symposium on Cloud Computing)
- **Deadline**: Abstract July 7, Paper July 14, 2026 (AoE)
- **Conference**: Singapore, November 18-20, 2026
- **Contributions**: C1 (GPU-aware Agent) + C2 (Server eviction optimization)
- **Format**: ACM sigconf, 9pt, anonymous, 12 pages + unlimited references
- **TODO before submission**:
  - [ ] Tuned vLLM baseline (watermark sweep, optimal max_num_seqs per workload)
  - [ ] 8-16 GPU scale-out experiment
  - [ ] Production workload trace replay
  - [ ] Ablation study (Agent-only vs Server-only vs both)
  - [ ] Comparison with CONCUR (AIMD-based admission)

## Core Contributions

**C1: GPU-Capacity-Aware Agent (Deterministic Admission)**
- Problem: Current agents use static thresholds (blind guess)
- Solution: Real-time credit protocol + bounded overcommit + proportional routing
- Key files: `src/inferloop/agent/agent_service/`

**C2: Server-Side Eviction Optimization (RTC Reactor Local Cache)**
- Problem: vLLM eviction → scheduler re-queue → re-prefill → spiral
- Solution: Local staging cache + priority re-dispatch + per-step cliff detection
- Key files: `src/inferloop/server/server_service/`

**C3: Unified C++ Backend Integration (Preprint only)**
- TensorRT-LLM (current), llama.cpp, Huawei Ascend/MindIE, Hygon DCU/DTK
- Narrow ILlmExecutor interface: Submit/Poll/QueryBudget

## Current Validation Path

- Local mock end-to-end validation: `./scripts/smoke.sh`
- Core unit/integration tests: `out/linux-debug/bin/test_inferloop`
- Cloud paper runs: `scripts/reproduce-paper.sh` + `experiments/orchestrators/`
