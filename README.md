# InferLoop

[![License](https://img.shields.io/badge/License-AGPL_3.0_only-blue.svg)](https://www.gnu.org/licenses/agpl-3.0.en.html)
[![Language](https://img.shields.io/badge/Language-C%2B%2B17-orange.svg)](https://en.cppreference.com/w/cpp/17)
[![Platform](https://img.shields.io/badge/Platform-Linux-lightgrey.svg)](https://www.kernel.org/)
[![Hardware](https://img.shields.io/badge/Hardware-CUDA%20%7C%20ROCm%20%7C%20CANN-blueviolet.svg)](#)
[![Paper](https://img.shields.io/badge/Paper-TechRxiv_Preprint-red.svg)](papers/inferloop/preprint/main.tex)

**InferLoop is a pure C++ inference service stack for predictable LLM latency under bursty online traffic.**

It is built for the failure mode that many online deployments eventually hit: **not eviction itself, but unbounded requeue after eviction**. InferLoop keeps admission deterministic at the Agent edge and keeps recovery local at the GPU boundary.

> InferLoop is **not anti-eviction**.  
> It is **anti-unbounded-eviction-spiral**.

**Tagline**: Pure C++ online LLM serving with deterministic admission and bounded local recovery.

---

## Why InferLoop

Most online LLM stacks fail in one of three ways:

- **Pessimistic reservation** wastes GPU capacity by reserving for worst-case outputs.
- **Optimistic oversubscription** reaches high throughput, but can devolve into repeated preemption and recompute when admission is blind.
- **Static concurrency caps** are blind to both request-side KV demand and real-time GPU-side KV supply.

InferLoop takes a different path:

- **Agent-assisted admission control**: the Agent routes only when a server can actually absorb work.
- **Bounded local recovery**: evicted requests stay near the GPU and are re-dispatched locally instead of being thrown back into an unbounded global queue.
- **Pure C++ service path**: no Python control plane, no GIL, no control-plane IPC in the hot path.

---

## Why Not vLLM

InferLoop is **not** trying to deny the value of on-demand KV allocation or eviction. Those are necessary for high-throughput GPU serving.

The design disagreement is elsewhere:

- **vLLM-style optimistic serving is powerful** when outputs are well-behaved and the control plane can tolerate disturbance.
- **Online bursty traffic is harsher** when re-prefill becomes expensive and admission is blind to real-time GPU conditions.
- **The real target here is unbounded requeue after eviction**, where an evicted request loses locality, loses priority, and re-enters a global queue while new traffic keeps flooding in.

InferLoop responds with:

- **Agent-side deterministic admission**
- **Server-side bounded oversubscription**
- **Local priority recovery instead of global requeue**

---

## 10 Seconds

If you only remember three things, remember these:

- **This is a service stack, not just an offline engine benchmark.**
- **The target problem is unbounded eviction spiral under bursty online traffic.**
- **The core design is Agent-side deterministic admission plus Server-side bounded local recovery.**

---

## 1 Minute

Run the local smoke test. You do **not** need an H100 or even a GPU to see the control loop and bounded recovery behavior.

```bash
./scripts/smoke.sh
```

If your environment uses a read-only default `WORK_ROOT`, run it with an explicit writable runtime root:

```bash
WORK_ROOT=$PWD/.tmp \
INFERLOOP_RUNTIME_ROOT=$PWD/.tmp/smoke \
INFERLOOP_SMOKE_VENV=$PWD/.tmp/smoke/.venv \
./scripts/smoke.sh
```

What you should expect from the smoke test:

- A local mock scheduler and agent come up.
- Sequential and overload phases both complete successfully.
- The bounded staging queue absorbs bursts beyond active slot capacity.
- The agent-side control loop closes and reopens admission instead of blindly flooding the server.

---

## Evidence

This repository is still evolving, but it already exposes concrete, reproducible evidence instead of just claims:

| Evidence | What you can verify now |
|---|---|
| `smoke.sh` | Sequential and overload phases complete successfully on a local mock path |
| Agent control loop | Admission closes and reopens under pressure instead of flooding blindly |
| Server recovery model | Bursts larger than active slot capacity are absorbed by a bounded local staging queue |
| CUDA path | A real CUDA backend path is compiled in and configurable |
| GGUF path | A GGUF-based model loading path is wired into the CUDA backend |

For deeper context, pair the smoke run with:

- Blog draft: [article-01-draft.md](blog/inferloop/doc/article-01-draft.md)
- Preprint source: [main.tex](papers/inferloop/preprint/main.tex)

---

## 10 Minutes

Validate the value proposition from three angles:

1. **Read the problem statement**  
   See the first blog draft: [article-01-draft.md](blog/inferloop/doc/article-01-draft.md)

2. **Read the system design**  
   See the preprint source: [main.tex](papers/inferloop/preprint/main.tex)

3. **Inspect the implementation**  
   Start with the scheduler and agent control path:
   - `src/inferloop/server/ifl_infer_scheduler.cpp`
   - `src/inferloop/agent/ifl_agent_service.cpp`

---

## Quick Start

### 1. Install Build Dependencies

InferLoop will bootstrap `vcpkg` automatically, but it still needs standard system build tools.

For Ubuntu / Debian:

```bash
sudo apt-get update
sudo apt-get install -y git curl zip unzip tar g++ cmake build-essential perl libasan8 libubsan1
```

For Fedora / RHEL / CentOS:

```bash
sudo dnf install -y git curl zip unzip tar gcc-c++ cmake make perl-IPC-Cmd perl-FindBin perl-File-Compare perl-File-Copy libasan libubsan
```

### 2. Source the Project Profile

```bash
echo 'source /path/to/inferloop/profile/profile.sh' >> ~/.bashrc
source ~/.bashrc
```

### 3. Build

```bash
./mk.sh -a -r
```

Release binaries are installed to `~/work/bin` and shared libraries to `~/work/lib`.

### 4. Run the Smoke Test

```bash
./scripts/smoke.sh
```

### 5. Inspect Results

After the smoke run, inspect:

- `~/work/smoke/results/mock_client_results.csv`
- `~/work/smoke/results/mock_overload_results.csv`
- `~/work/smoke/log/server_stdout.log`

---

## Real GPU Status

InferLoop already contains a real CUDA backend path and a GGUF-based model loading path. A minimal NVIDIA path can be built and initialized with:

- `INFERLOOP_USE_CUDA_ENGINE=ON`
- a visible NVIDIA device at runtime
- a GGUF model path in `src/inferloop/server/ifl_server.yaml`

Current development focus is turning the CUDA path from "compiled-in and configurable" into a fully validated real-GPU serving path across more hardware targets.

---

## Architecture Notes

InferLoop is organized around two cooperating roles:

- **Agent**: observes server-side state and performs deterministic admission.
- **Server**: executes bounded oversubscription, local eviction, and local priority re-dispatch.

This split is intentional. The system does not try to eliminate eviction. It tries to keep eviction **bounded, local, and recoverable**.

In one sentence:

- **Agent decides whether work may enter. Server decides how local recovery happens once pressure appears.**

### Minimal Mental Model

```text
Client traffic
    |
    v
Agent
  - observes queue pressure and response timing
  - performs deterministic admission
    |
    v
Server
  - runs bounded oversubscription
  - keeps evicted work local
  - re-dispatches locally before admitting new global work
    |
    v
GPU
```

The important boundary is this:

- **Admission happens before overload reaches the server.**
- **Recovery happens locally after pressure appears.**

For the detailed narrative and motivation, see:

- Blog draft: [article-01-draft.md](blog/inferloop/doc/article-01-draft.md)
- Preprint source: [main.tex](papers/inferloop/preprint/main.tex)

---

## 🤝 Join the InferLoop Co-creation (算力与论文众筹)

InferLoop is an active research and engineering project. While our C++ core reactor and closed-loop protocol are fully implemented, some hardware backends (Huawei Ascend CANN, AMD ROCm, Hygon DCU) currently run on mock stubs. **We need your help to make them production-ready!**

We are launching a **Crowdfunding & Co-creation Program** to bridge the gap between academic research and heterogeneous hardware engineering.

### How to Participate:

1. **Hardware Providers (算力众筹)**:
   * If you have access to GPU/NPU hardware (NVIDIA A10/L40S/RTX4090, AMD MI300, Huawei Ascend 910B/910C, Hygon DCU) and are willing to provide a temporary remote test environment (SSH, Dev Container, or Jupyter Notebook) for debugging, please **[Open an Issue with the `hardware-provider` label](https://github.com/loopforge-labs/inferloop/issues/new?title=[Hardware]+Lending+<GPU_MODEL>+for+Testing)**.
   * Our core engineering team will log into your environment, adapt the native kernels (CANN, ROCm, cuBLAS), and ensure the benchmarking suite passes.

2. **Paper Co-authorship (论文众筹)**:
   * Our preprint paper is hosted in `papers/inferloop/preprint/main.tex`. 
   * If you contribute significant hardware resources or help implement/optimize core C++ operators (e.g., adapting CANN attention ops or ROCm GEMM kernels), you will be invited as a **Co-author** on our TechRxiv preprint and subsequent formal conference submissions!
   * Please pitch your ideas, claim tasks, or discuss optimization strategies in our **[GitHub Discussions](https://github.com/loopforge-labs/inferloop/discussions)**.

### 🔒 Privacy & Open Source Compliance
* **Preferred Public Channels**: For general technical discussions, hardware coordination, and task assignments, please use GitHub Issues and Discussions. For direct commercial contact or private security coordination, see [COMMERCIAL.md](COMMERCIAL.md) and [SECURITY.md](SECURITY.md).
* **Commit Privacy**: We highly recommend configuring Git to use GitHub's `noreply` email address before pushing commits to prevent your real email from being exposed in the public `git log`:
  ```bash
  git config --global user.email "YOUR_GITHUB_ID+username@users.noreply.github.com"
  ```

---

## 📄 License
InferLoop is licensed under the [GNU Affero General Public License v3.0 only](LICENSE) (`AGPL-3.0-only`).

This means the project is distributed under a strong copyleft license, including for networked use covered by the AGPL.

For commercial cooperation, commercial licensing, production support, or custom backend and hardware integration, see [COMMERCIAL.md](COMMERCIAL.md). For private security reporting, see [SECURITY.md](SECURITY.md).

## 🤝 Project Policies

- Contribution guide: [CONTRIBUTING.md](CONTRIBUTING.md)
- Security reporting: [SECURITY.md](SECURITY.md)
