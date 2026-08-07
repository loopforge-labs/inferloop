# 与 llama.cpp / vLLM / TRT-LLM 严格对比方法论

> 原则：**只记录可复现的实测数据，不伪造未执行堆栈的数值。** 任一引擎在本制品中未执行时，
> 其数据行必须标记为 `NOT-EXECUTED`，并给出可复现的执行脚本。
> 完整的工程叙事与技术哲学见 [BENCHMARK_AND_ARCHITECTURE.md](BENCHMARK_AND_ARCHITECTURE.md)。

> ### 当前状态（2026-08-07）
>
> | 对比 | 状态 | 证据 |
> | --- | --- | --- |
> | InferLoop 7B Q4（LLAMA）vs Ollama 0.11.4 | **已执行（公平复跑：CPUSET 0-15、强制 CPU、逐轮不同 prompt 打破 KV 缓存）** | `benchmark/run_qwen7b_comparison.sh` → `evidence/20260807-qwen25-7b-q4km-x86_64-docker/comparison/`；摘要见 [perf_report](perf_report_qwen7b_q4.md) / README |
> | vs 裸 llama.cpp / vLLM / TRT-LLM（本 CPU 制品） | `NOT-EXECUTED` | 脚本占位见第 5 节 |
> | Jetson Orin NX T806 · Qwen3.5-4B Q8（商用 CUDA 后端，框架多后端之一） | **已执行（真机，商用发布线）** | 商用发布线归档（NDA / 演示联系商务渠道） |
>
> 0.5B 资格仍用固定 233 token-step HF workload（单实例 32.94 / 4 实例 106.59 token/s，
> 扩展 81%）——这是推理层口径，**不得**与 HTTP decode tok/s 或 Jetson 数字混比。
> 内存边界与失败模式仍是第 3 节的核心；速度只接受同口径实测。

## 1. 对比目的

回答三个问题：

1. 在相同的嵌入式预算（内存上限、CPU 配额、禁 swap）下，各引擎能否完成“启动 → prefill →
   连续 decode → 重复请求”全流程，且 `oom=0 oom_kill=0`、退出码不为 137？
2. 在预算不足时，引擎是“受控拒绝”还是“被内核 OOM killer 杀死”？
3. 在相同的冻结模型与固定 prompt 下，TTFT、inter-token 时延、tokens/s 与输出一致性如何？

## 2. 固定条件（必须一致）

| 条件 | 值 |
| --- | --- |
| 模型 | Qwen2.5-0.5B-Instruct（冻结 revision，同一 artifact digest） |
| 提示词 | 固定短 prompt（如 “The capital of France is”） |
| 生成参数 | greedy（temperature=0）、max_tokens 固定 |
| 内存上限 | 12 GiB（正向）；768 MiB（反向 OOM 门） |
| swap | 0（`--memory-swap == --memory`） |
| CPU | 8 vCPU；记录各引擎实际线程参数 |
| 进程数 | `--pids-limit=256` |
| 度量 | TTFT、tokens/s、`memory.peak`、`memory.events`、退出码 |
| **竞品版本标识** | **必填**，见下 |

### 2.1 版本标识（缺失即数据无效）

任何竞品数据行都必须附带精确的版本标识，否则该行**不得进入对比表**：

| 引擎 | 必填字段 | 示例 |
| --- | --- | --- |
| llama.cpp | git commit / release tag、构建参数、量化格式 | `b4351`，`LLAMA_BLAS=OFF`，GGUF F16 |
| vLLM | pip 版本、CUDA 版本、GPU 型号 | `vllm==0.6.3`，CUDA 12.4，A10 |
| TRT-LLM | 版本、TensorRT 版本、engine 构建参数 | `0.13.0`，TRT 10.4 |
| InferLoop | 版本号、镜像 digest、模型 SHA-256 | `0.1.2`，`sha256:728f9b0…` |

同时必须记录宿主机 CPU 型号、内核版本与 cgroup 版本——脱离硬件的 tokens/s 没有意义。

### 2.2 7B Q4 同配置对标 profile（已执行 vs Ollama）

面向 Ollama / llama.cpp 的速度对标使用独立 profile：

| 条件 | 值 |
| --- | --- |
| 模型 | Qwen2.5-7B-Instruct `Q4_K_M`，**同一 GGUF SHA-256** |
| 包络 | **16 GiB / 8 vCPU**，`--memory-swap == --memory`，`--pids-limit=512` |
| InferLoop | 镜像 `inferloop-edge-runtime:0.1.2-qwen7b-q4km`，`INFERLOOP_BACKEND=LLAMA`，`cpu_device_count=1`，`n_threads=8`，ChatML |
| Ollama | `ollama/ollama:0.11.4`，`num_thread=8`，`num_gpu: 0` + `OLLAMA_NUM_GPU=0` / `OLLAMA_GPU_LAYERS=0`（强制 CPU），Modelfile 使用 **同一 ChatML 模板**（`prompt_eval_count` 必须与 InferLoop 一致；fair 复跑带 `Run N:` 前缀后为 **25**） |
| 度量 | 流式 TTFT、decode tok/s（warmup 后 measured runs 的 median） |
| KV 缓存公平性 | **必须打破跨请求 KV 缓存**：Ollama 会缓存 prompt 前缀，同 prompt 复测会命中缓存（~100 ms 假 TTFT）。每轮测量用不同前缀 nonce（`Run N: …`），warmup 用独立 prompt，两侧均无法复用缓存前缀 |
| CPU 亲和 | 两侧容器同加 `--cpus=8 --cpuset-cpus=0-15`（P-core 子集，避免大小核迁移抖动），`OMP_NUM_THREADS=8` |

**公平复跑（2026-08-07，`evidence/20260807-qwen25-7b-q4km-x86_64-docker/comparison/`，3 measured runs，逐轮不同 prompt 打破
KV 缓存，两侧强制 CPU）**：
InferLoop（ggml b9030 hybrid patch）TTFT **395.4 ms**（393.9/395.4/417.1） / decode
**9.75 tok/s**（9.75/9.69/9.89）；Ollama 0.11.4 TTFT **476.3 ms**（502.9/476.3/471.9） /
decode **9.87 tok/s**（9.87/9.86/9.89；`prompt_eval_duration` 中位 ~455–483 ms，即真实 prefill，
与 InferLoop 同量级）。TTFT 领先 ~17%，decode 本回合基本持平（9.75 vs 9.87 tok/s）
（详见 [perf_report](perf_report_qwen7b_q4.md) §20）。

> ⚠️ **修正记录**：早期同 prompt 复跑（warmup + N×相同 prompt）Ollama 显示 TTFT ~144 ms，是
> **Ollama 跨请求 KV 缓存命中**（`prompt_eval_duration` ~100 ms），并非真实 prefill。同容器实测
> 全新 prompt 的 Ollama 真实 prefill 为 ~440-600 ms（约 50 tok/s），与 InferLoop/de4c07f93 一致。
> 对比脚本已内建 KV 缓存破除（见上表），两侧数字均为真实解码时间。

不得混用本页 0.5B F16 资格数据。多 GiB GGUF 由用户按脚本下载并校验，不进入源码仓库。

### 2.3 Jetson 商用路径（T806）profile

| 条件 | 值 |
| --- | --- |
| 硬件 | NVIDIA Orin NX 16GB（T806），SM87，MAXN / GPU 918 MHz |
| 模型 | Qwen3.5-4B InferLoop weight-only Q8 |
| 资格 | Server **385/385 PASS**；Agent live E2E 全绿 |
| 在线 | 文本流式 TTFT **≈1.37–1.40 s**；客户端 ITL avg **≈55.9 ms** |
| 热点 | `KQ8Linear` ~94% GPU kernel；M=1 有效带宽 **~88 GB/s** / 流上限 **91.1 GB/s** |

证据：商用发布线归档（NDA / 演示联系商务渠道）。此表与 CPU 体验 7B **禁止混比**。

## 3. 指标定义

- **TTFT**：请求发出到第一个生成 token 到达的时间。
- **inter-token 时延**：相邻生成 token 到达间隔（P50/P95）。
- **tokens/s**：生成阶段 token 数 / 生成阶段耗时。
- **启动成功**：服务就绪并可接受请求。
- **反向 OOM 门**：在 768 MiB 上限下，进程必须给出明确容量原因并退出（退出码非 137），
  `memory.events` 中 `oom=0 oom_kill=0`。

## 4. 公平性声明（Fairness Disclaimer）

1. 对比双方按官方文档启用其声称的优化，不使用“配残对手”的方式制造差距；任何调整必须在
   报告中逐项列明（如 vLLM 的 continuous batching、llama.cpp 的原生 CPU 路径）。
2. 未在本制品内执行的引擎，其数据行必须标记 `NOT-EXECUTED`，不填推测数值。
3. 缺少第 2.1 节版本标识的数据行一律作废，不得进入对比表。
4. **对我方不利的结果同样如实记录**，不做选择性呈现、不改换度量口径；在同配置实测前，
   同样不把竞品公开数字与我方不同口径数据强行比较。
5. 不把"设计取向"写成"实测结论"。未实测的竞品行为只能描述为公开设计取向，并明确标注。
6. 执行脚本随仓库发布（`benchmark/`），第三方可自行复跑；发现方法缺陷请以 issue 指正。
7. 每次对比结果只对指定的 build identity、镜像 digest、模型 digest 与设备 profile 有效，
   不能外推为跨版本常量或 GPU/NPU 生产版资格。

## 5. 执行器

| 引擎 | 脚本 | 说明 |
| --- | --- | --- |
| InferLoop Edge Runtime | `scripts/run.sh test` / `scripts/collect_evidence.sh` | 本仓库自带 |
| InferLoop 7B vs Ollama | `benchmark/run_qwen7b_comparison.sh` | **已执行**；输出 `inferloop.json` / `ollama.json` |
| llama.cpp | `benchmark/run_llama_cpp.sh` | 需要 llama-server + 同源 GGUF（仍 `NOT-EXECUTED`） |
| vLLM | `benchmark/run_vllm.sh` | 需要 CUDA 目标机 |
| TRT-LLM | `benchmark/run_trtllm.sh` | 需要 TensorRT-LLM 目标机 |

每个脚本输出统一的 `result.json` / `*.json` 与附属证据，供汇总表使用。

## 6. 结果汇总与证据

- 7B 对照归档到 `…/evidence/<日期>-qwen25-7b-q4km-x86_64-docker/comparison/`
  （CPUSET 0-15 公平复跑，本仓库随包）。
- 0.5B 资格运行归档到 `evidence/<日期>-<模型>-<架构>-docker/`。
- Jetson 商用证据在商用发布线归档（NDA / 演示联系商务渠道），不在本仓库。
- 未执行的引擎行必须保留，状态为 `NOT-EXECUTED`，不填入推测数值。

## 7. 已知边界

- 本 CPU 体验容器不含 CUDA，vLLM/TRT-LLM 无法在本制品内执行；其对比行在 CPU 体验证据中
  为 `NOT-EXECUTED`。Jetson 商用路径已单独在 Orin NX 上资格，不替代本表。
- 7B Q4 对标时，InferLoop 与 Ollama 必须读取**同一个** GGUF，且 ChatML 后
  `prompt_eval_count` 一致；早期用 `{{ .Prompt }}` 裸模板（14 token）的结果作废。
- CPU 体验数字不代表 GPU/NPU 商用版；Jetson 数字不代表本 CPU 镜像。
