# InferLoop: A Unified C++ LLM Serving Framework with Closed-Loop Admission Control

[![License](https://img.shields.io/badge/License-AGPL_3.0_only-blue.svg)](https://www.gnu.org/licenses/agpl-3.0.en.html)
[![Language](https://img.shields.io/badge/Language-C%2B%2B17-orange.svg)](https://en.cppreference.com/w/cpp/17)
[![Platform](https://img.shields.io/badge/Platform-Linux-lightgrey.svg)](https://www.kernel.org/)
[![Hardware](https://img.shields.io/badge/Hardware-CUDA%20%7C%20ROCm%20%7C%20CANN-blueviolet.svg)](#)
[![Paper](https://img.shields.io/badge/Paper-TechRxiv_Preprint-red.svg)](papers/inferloop/preprint/main.tex)

**InferLoop** is a high-performance, unified C++ LLM serving framework designed specifically for low-latency, high-concurrency online streaming workloads on heterogeneous hardware (NVIDIA CUDA, AMD ROCm, Huawei Ascend CANN, Hygon DCU). 

By replacing traditional static concurrency thresholds with a **closed-loop, credit-based flow control protocol** and introducing a **server-side local bounded cache**, InferLoop eliminates the catastrophic preemption-recompute spirals that plague high-concurrency LLM deployments while maintaining $>99\%$ GPU kernel utilization.

---

## 🌟 Key Architectural Contributions

### 1. GPU-Capacity-Aware Agent (C1) — Closed-Loop Flow Control
Traditional API gateways use static concurrency caps (`max_concurrent=N`)—a blind guess that is either too conservative (starving the GPU) or too aggressive (triggering OOM/preemption). 
* **Credit Protocol**: InferLoop's Agent maintains a real-time credit ledger for each GPU Server. Credits are **piggybacked on every streaming token response** with zero extra network round-trips.
* **Deterministic Admission**: A request is routed only when a server has confirmed physical capacity. When all servers are saturated, the Agent queues requests locally and propagates **TCP backpressure** upstream, preventing server-side overload.

### 2. Server-Side Local Bounded Cache (C2) — Bounded Preemption Spirals
In traditional engines (like vLLM), when memory pressure forces preemption, evicted requests are thrown back to a global external queue where they must re-compete for admission, triggering an unbounded preemption-recompute spiral.
* **Local Staging Cache**: InferLoop retains preempted requests' metadata in a co-located host-memory cache (`m_cachedJobs`) at the GPU boundary.
* **Priority Re-dispatch**: Upon the next completion that frees KV capacity, the local cache is popped **before** admitting new staged requests, re-dispatching the evicted request locally in the *same event-loop tick*.
* **Bounded Spiral**: The local cache is strictly bounded by `m_maxCachedJobs`. Once full, new requests are rejected with `QUEUE_FULL`, ensuring **zero OOM** and keeping the preemption spiral mathematically bounded.

### 3. Unified C++ Multi-Backend Framework (C3) — Sub-Microsecond Event Loop
InferLoop is built entirely in C++17 on top of a share-nothing Run-to-Completion (RTC) reactor framework, eliminating PyTorch/Python overhead:
* **No GIL / No IPC**: The entire admission control, staging queue, and GPU dispatch execute in a single address space, avoiding Python's Global Interpreter Lock (GIL) and ZMQ IPC overhead (~100μs per message).
* **Hardware Portability**: A narrow, hardware-agnostic executor interface (`Submit`, `Poll`, `QueryBudget`) wraps native backends (TensorRT-LLM, llama.cpp, CANN, ROCm) with consistent scheduling semantics.

---

## 🔍 Why Clone InferLoop?

> **Don't take our word for it—watch the preemption spiral collapse in real time.**

You don't need an expensive H100 or a complex Kubernetes cluster to see InferLoop in action. We have built a fully-functional **C++ Scheduler Mock & Benchmarking Suite** that lets you simulate sustained, high-concurrency online bursts on your local machine.

By running our local smoke test, you will spin up a mock C++ scheduler and client, and see with your own eyes:
1. How a sustained overload burst triggers local evictions.
2. How the evicted requests are immediately parked in the local bounded cache and re-dispatched with top priority.
3. How the system remains perfectly stable, completing all requests without OOM, while a static-threshold system under the same load collapses into an infinite preemption-recompute loop.

---

## 🚀 Quick Start (One-Click Build & Run)

### 1. Prerequisites (系统依赖准备)

Before building, please ensure your system has the standard development tools and package managers installed. While the build script `./mk.sh` will **automatically clone and bootstrap `vcpkg`** if it is missing, it **cannot** automatically install system-level packages (which require `sudo` privileges).

Please run the appropriate command for your Linux distribution:

* **For Ubuntu / Debian derivatives**:
  ```bash
  sudo apt-get update
  sudo apt-get install -y git curl zip unzip tar g++ cmake build-essential perl libasan8 libubsan1
  ```

* **For Fedora / CentOS / RHEL derivatives**:
  ```bash
  sudo dnf install -y git curl zip unzip tar gcc-c++ cmake make perl-IPC-Cmd perl-FindBin perl-File-Compare perl-File-Copy libasan libubsan
  ```

> 💡 **First-time Installation Notes (初次安装注意事项)**:
> 1. **Network Connectivity (网络要求)**: The first build will clone `vcpkg` from GitHub and download various third-party dependencies (such as `openssl`, `llama.cpp`, `yaml-cpp`, `fmt`). Ensure your machine has stable internet access.
> 2. **Build Time (编译耗时)**: The initial build downloads and compiles all dependencies from source, which may take **5 to 15 minutes** depending on your CPU and network speed. Subsequent incremental builds will be extremely fast (under a few seconds).

### 2. Environment Setup

InferLoop uses a single file `profile/profile.sh` as the source of truth for build and runtime environment variables.

Add the following to your `~/.bashrc` (replace `/path/to/inferloop` with your actual repository path):
```bash
echo 'source /path/to/inferloop/profile/profile.sh' >> ~/.bashrc
source ~/.bashrc
```

### 3. One-Click Build

To compile the release build:
```bash
./mk.sh -a -r
```
*The compiled binaries (`inferloop_server`, `inferloop_agent`) and libraries will be installed to `~/work/bin` and `~/work/lib`.*

### 4. One-Click Smoke Run
Run the local benchmarking suite to verify the closed-loop scheduler under a high-concurrency burst:
```bash
./scripts/smoke.sh
```

### 5. Inspecting Benchmarking Results
Once the smoke run completes, you can inspect the detailed CSV results and logs under `~/work/smoke`:
* **Client Results**: `~/work/smoke/results/mock_client_results.csv` (contains TTFT, E2E latency, and token counts for each request).
* **Overload Results**: `~/work/smoke/results/mock_overload_results.csv` (shows preemption and recovery statistics under burst load).
* **Stdout Logs**: `~/work/smoke/log/server_stdout.log` (watch the sub-millisecond scheduling rounds and local eviction/promotion ticks).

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
* **No Public Emails**: To protect your privacy and prevent spam, we do not list personal emails or WeChat contacts. All technical discussions, hardware coordination, and task assignments are conducted openly and transparently via GitHub Issues and Discussions.
* **Commit Privacy**: We highly recommend configuring Git to use GitHub's `noreply` email address before pushing commits to prevent your real email from being exposed in the public `git log`:
  ```bash
  git config --global user.email "YOUR_GITHUB_ID+username@users.noreply.github.com"
  ```

---

## 📄 License
InferLoop is licensed under the [GNU Affero General Public License v3.0 only](LICENSE) (`AGPL-3.0-only`).

This means the project is distributed under a strong copyleft license, including for networked use covered by the AGPL.

For commercial cooperation, commercial licensing, production support, or custom backend and hardware integration, see [COMMERCIAL.md](COMMERCIAL.md) and contact InferLoopLabs separately through GitHub Issues or Discussions.

## 🤝 Project Policies

- Contribution guide: [CONTRIBUTING.md](CONTRIBUTING.md)
- Security reporting: [SECURITY.md](SECURITY.md)
