# Contributing Benchmark Results

InferLoop follows the same community benchmark model as [llama.cpp](https://github.com/ggerganov/llama.cpp/discussions/15013):

> **You run it, you post it.**  
> We don't own the hardware — the community does.

---

## Quick steps

```bash
# 1. build for your platform
cmake -DCMAKE_BUILD_TYPE=Release \
      -DINFERLOOP_USE_CUDA_ENGINE=ON \   # or LLAMA / ASCEND / DCU
      -B build && cmake --build build -j

# 2. run the benchmark (edit env vars as needed)
HARDWARE="NVIDIA A100 80G"  \
BACKEND=cuda-engine          \
INSTALL_ROOT=build/install   \
MODEL_PATH=/path/to/model.gguf \
bash benchmarks/run_bench.sh

# 3. copy the printed rows into benchmarks/RESULTS.md
# 4. open a PR with title: bench: add <hardware> results
```

---

## Platform guides

### NVIDIA CUDA (cuda-engine)
Build with `-DINFERLOOP_USE_CUDA_ENGINE=ON`.  
Requires CUDA ≥ 12.0 and FlashInfer.

### NVIDIA CUDA (llama.cpp)
Build with `-DINFERLOOP_USE_LLAMA=ON`.  
No extra dependencies.

### Huawei Ascend 910 / 910B
**Option A — real hardware:**  
Install CANN ≥ 8.0 and build with `-DINFERLOOP_USE_ASCEND=ON`.

**Option B — functional test on NVIDIA GPU via cann-on-gpu:**  
```bash
# clone cann-on-gpu and build the stub library
git clone https://github.com/cosdt/cann-on-gpu
cd cann-on-gpu && cmake -B build && cmake --build build -j
export CANN_ON_GPU_ROOT=$(pwd)/build/install

# build InferLoop with the stub
cmake -DINFERLOOP_USE_ASCEND=ON \
      -DINFERLOOP_CANN_ON_GPU_ROOT=${CANN_ON_GPU_ROOT} \
      -B build && cmake --build build -j

# benchmark (BACKEND=ascend, but running on NVIDIA hardware)
HARDWARE="Huawei Ascend 910B via cann-on-gpu on RTX 4090" \
BACKEND=ascend INSTALL_ROOT=build/install \
bash benchmarks/run_bench.sh
```
Results labeled with `cann-on-gpu` show functional correctness; treat
absolute numbers as proxy, not production Ascend performance.

### Hygon DCU
Build with `-DINFERLOOP_USE_DCU=ON`.  
Requires ROCm ≥ 6.0 (DCU flavour).

---

## Result format

The benchmark script outputs one markdown table row per concurrency level:

```
| NVIDIA A100 80G | cuda-engine | 16 | 2341 | 18432 | 6720 | 64/64 | 2026-06 |
```

Paste all rows into the appropriate section of `benchmarks/RESULTS.md`.

---

## What we do *not* accept

- Results from cloud instances you cannot identify (vague "cloud A100" is fine,
  "some VM" is not).
- Results with `recv/sent` < 80% (indicates too-high load or crashes).
- Results with a model other than the standard benchmark model unless you add a
  new clearly labelled section.

---

Thank you for contributing hardware coverage!
