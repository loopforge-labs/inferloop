# InferLoop — Community Benchmark Results

> **How to contribute** → run `bash benchmarks/run_bench.sh`, copy the printed
> markdown rows, and open a PR against this file.  
> Keep rows sorted by `conc` (concurrency) within each hardware section.

## What the columns mean

| column | meaning |
|---|---|
| **hardware** | GPU / NPU / CPU model and memory |
| **backend** | inference backend used (`llama.cpp`, `cuda-engine`, `ascend`, `dcu`, `mock`) |
| **conc** | number of concurrent requests sent |
| **TTFT P50 (μs)** | median Time-To-First-Token latency |
| **E2E P50 (μs)** | median end-to-end latency (full generation) |
| **tok/s** | aggregate output throughput (tokens / second) |
| **recv/sent** | requests successfully completed / total sent |
| **date** | YYYY-MM when the result was recorded |

Default benchmark parameters (set via env before running):

```
PROMPT_MEAN=512   MAX_NEW_TOKENS=128   REQUESTS_PER_LEVEL=64
```

---

## Submitting results

1. Clone the repo and build for your platform (see [BUILD.md](../docs/BUILD.md)).
2. Run the benchmark:

```bash
# NVIDIA GPU example
HARDWARE="NVIDIA RTX 4090 24G" BACKEND=cuda-engine \
  INSTALL_ROOT=out/inferloop-engine-cuda \
  MODEL_PATH=/models/Qwen2.5-0.5B-Instruct.Q4_0.gguf \
  bash benchmarks/run_bench.sh

# Huawei Ascend example (cann-on-gpu on NVIDIA hardware)
HARDWARE="Huawei Ascend 910B via cann-on-gpu" BACKEND=ascend \
  INSTALL_ROOT=out/inferloop-ascend \
  bash benchmarks/run_bench.sh

# Mock mode (any machine, functional test only — no GPU required)
bash benchmarks/run_bench.sh
```

3. Copy the printed markdown rows into the table below.
4. Open a PR titled `bench: add <hardware> results`.

---

## Results

### Mock / CPU (functional validation — no GPU required)

| hardware | backend | conc | TTFT P50 (μs) | E2E P50 (μs) | tok/s | recv/sent | date |
|---|---|---:|---:|---:|---:|---:|---|
| _(run `bash benchmarks/run_bench.sh` and paste here)_ | mock | - | - | - | - | - | - |

---

### NVIDIA CUDA (`cuda-engine` backend)

| hardware | backend | conc | TTFT P50 (μs) | E2E P50 (μs) | tok/s | recv/sent | date |
|---|---|---:|---:|---:|---:|---:|---|
| _(your result here)_ | cuda-engine | - | - | - | - | - | - |

---

### NVIDIA CUDA (`llama.cpp` backend)

| hardware | backend | conc | TTFT P50 (μs) | E2E P50 (μs) | tok/s | recv/sent | date |
|---|---|---:|---:|---:|---:|---:|---|
| _(your result here)_ | llama.cpp | - | - | - | - | - | - |

---

### Huawei Ascend (`ascend` backend)

| hardware | backend | conc | TTFT P50 (μs) | E2E P50 (μs) | tok/s | recv/sent | date |
|---|---|---:|---:|---:|---:|---:|---|
| _(your result here)_ | ascend | - | - | - | - | - | - |

---

### Hygon DCU (`dcu` backend)

| hardware | backend | conc | TTFT P50 (μs) | E2E P50 (μs) | tok/s | recv/sent | date |
|---|---|---:|---:|---:|---:|---:|---|
| _(your result here)_ | dcu | - | - | - | - | - | - |

---

## Comparative summary (filled in by maintainers)

Once enough data is collected, we will post an analysis in
[docs/BENCHMARK_ANALYSIS.md](../docs/BENCHMARK_ANALYSIS.md) and
the project blog.

---

*Last updated by maintainers: 2026-06-24*
