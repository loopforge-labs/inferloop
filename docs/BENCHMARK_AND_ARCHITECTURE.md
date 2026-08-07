# 为什么"不 OOM"比"跑得快"更难证明

> InferLoop Edge Runtime（CPU Experience Edition）技术说明。
> 本文只谈工程方法与验收标准，不披露算子实现细节。
> **本文不含任何未经我们实测的竞品性能结论。**

## 0. 先说结论边界

**当前默认体验镜像为 7B Q4 LLAMA**（16 GiB / 8 vCPU，LLAMA backend：共享 llama.cpp/ggml
图执行栈 + 运行时 CPU 变体分发）。0.5B F16 资格包（12 GiB）是官方正确性 / 内存治理资格线：
其算子是 AVX2/VNNI 参考实现，已启用算子级多线程（该组数字采集于多线程上线之前，
每实例单线程）。固定的 233 token-step HF workload 实测单实例 **32.94 token/s**，
4 实例聚合 **106.59 token/s**，负载下单实例 **26.65 token/s**，扩展效率 **81%**
（见第 4 节）。这些数字是推理层固定工作量口径，不等同于 HTTP 生成阶段 tokens/s。

**另已实测（勿与上表混比）**：

| 路径 | 条件 | 结果摘要 |
| --- | --- | --- |
| CPU 体验 · 7B Q4 LLAMA | 16 GiB / 8 vCPU + `--cpuset-cpus=0-15`，公平 ChatML vs Ollama 0.11.4（强制 CPU） | TTFT **395 / 476 ms**（0.83×）；decode **9.75 / 9.87 tok/s**（≈持平） |
| 商用加速卡 · Jetson Orin NX T806（框架多后端 CUDA / 昇腾 / 海光 DCU，当前仅 CUDA 完成真机调试） | Qwen3.5-4B Q8，MAXN/918 MHz | 在线 TTFT **≈1.37–1.40 s**；客户端 ITL **≈56 ms**；`KQ8Linear` ~**88 GB/s**（≈带宽 97%） |

7B 证据：`benchmark/run_qwen7b_comparison.sh` →
`evidence/20260807-qwen25-7b-q4km-x86_64-docker/comparison/`（本仓库随包）；Jetson 真机
证据在商用发布线归档（演示请联系商务渠道）。

**框架后端矩阵（支持 ≠ 已实测）**：InferLoop 为多后端推理框架，`ENGINE_CUDA` / `ENGINE_ASCEND`
（华为昇腾 NPU）/ `ENGINE_DCU`（海光 DCU）/ `ENGINE_CPU` 等后端均已接入；真机调试与资格
当前仅覆盖 **CUDA**（Jetson T806，见上表）。昇腾 / DCU 在目标设备真机资格完成前**不公布
性能数字**，也不宣称"已支持"之外的调试结论。本 CPU 体验版即 `ENGINE_CPU`/LLAMA 路径。

本文讨论的是另一个维度：**在固定内存预算下，服务的行为是否可预测、可证明、可复现。**
把这两个维度混为一谈，是边缘部署事故的常见起点。

## 1. 边缘常驻场景的真实约束

数据中心推理与边缘常驻推理，失败代价不同：

| | 数据中心 | 边缘常驻盒子 |
| --- | --- | --- |
| 内存余量 | 通常充裕，可弹性扩容 | 固定，常与其他业务进程共享 |
| 进程被杀 | 调度器重新拉起，损失有限 | 可能无人值守，重启代价高 |
| 现场可观测性 | 完整监控栈 | 常常只有一份事后日志 |
| 优化目标 | 吞吐 / 成本 | **可预测性 / 不中断** |

在边缘场景里，"平均很快但偶尔被 OOM killer 杀掉"比"稳定但慢"更糟糕：
被 `SIGKILL` 杀死的进程来不及留下任何现场，问题无法复现，也就无法修复。

## 2. 设计取向的差异（不是优劣判断）

llama.cpp、vLLM、TRT-LLM 都是优秀且成熟的项目，它们的第一性目标是**最大化吞吐与硬件利用率**，
这在其目标场景中完全正确。本项目的第一性目标不同：**让内存上界成为可证明的不变量**。

| 维度 | 吞吐优先的设计取向 | InferLoop Edge Runtime |
| --- | --- | --- |
| 首要目标 | token/s 与硬件利用率 | 内存上界可证明、行为可复现 |
| 内存不足时的裁决者 | 多数情况下是内核 OOM killer | 服务自身，在 admission 阶段 |
| 预算真值来源 | 常以宿主机可用内存为准 | 显式预算、cgroup `memory.max`、RLIMIT **取最小** |
| 失败模式 | 进程被杀（exit 137），现场丢失 | 受控拒绝，输出精确内存账目，退出码非 137 |
| 原始速度 | 需同配置实测 | 0.5B 固定 workload + 7B vs Ollama 已测；Jetson 见上表 |

> ⚠️ **重要**：上表右列是我们的实测结论，左列是对**公开设计取向**的概括，
> **不是对竞品失败模式的逐项实测**。速度对比必须同硬件、同模型、同 prompt，并标注版本号
> （方法论见 [comparison_methodology.md](comparison_methodology.md)）。
> **已执行**：InferLoop 7B Q4 vs Ollama 0.11.4（Docker 同包络）。
> **仍为 `NOT-EXECUTED`**：本制品内 vs 裸 llama.cpp / vLLM / TRT-LLM。

## 2.5 公开架构分层视图（不含实现细节）

```text
OpenAI 兼容 HTTP 入口（单进程）
        │
        ▼
调度层：多实例注册 · 容量快照 · 请求分发
        │
        ▼
请求生命周期：排队 → 准入 → 连续批处理 → 流式解码 → 终态/取消
        │
        ▼
资源层：固定预算账本 · cgroup 感知探测 · 受控准入（fail-closed）
        │
        ▼
推理层：多后端（CUDA / 昇腾 NPU / 海光 DCU / CPU）· 有界分页 KV · 预填充/解码 · 采样（greedy/top-k/top-p）
        │
        ▼
宿主层：对齐分配器 · 统一内存拓扑 · 无 GPU 依赖
```

本文只描述能力边界与设计取向，不披露算子、调度与内存账本的具体实现。实现细节以
InferLoop 内部设计文档为准。

## 3. 设计原则

1. **先估算，再分配** —— 用冻结的模型 artifact、shape 与运行配置，在冷启动前完成显式内存估算。
2. **预算取最小** —— 显式配置、cgroup `memory.max`、进程 RLIMIT 三者取最小值作为唯一真值，
   不以宿主机可用内存为准。
3. **拒绝优于崩溃** —— 预算不足时在 cold-load / admission 阶段主动退出，并输出完整账目：
   `freeMB` / `requiredMB` / `mappedMB` / `residentWeightMB` / `conversionMB`。
4. **有界 paged KV** —— 峰值内存不随上下文长度二次膨胀。这是**内存上界约束**，不是性能优化。
5. **单一服务生命周期** —— 排队、准入、批处理、流式输出、取消、容量发布与生产版共用，
   CPU 不另起炉灶，避免"体验版通过、生产版行为不同"。

具体算法不展开；每条原则的效果都对应第 4 节中一道可复现的门。

## 4. 验收标准与实测数据

**0.5B 资格包固定条件**：x86_64、Qwen2.5-0.5B-Instruct F16 冻结 artifact、12 GiB 内存、
8 vCPU、`--memory-swap == --memory`、`--pids-limit=256`、`--read-only`、cgroup v2。

| 门 | 通过标准 | 2026-08-05 实测 |
| --- | --- | --- |
| 正向内存 | `memory.peak` < `memory.max`，`oom=0 oom_kill=0` | 1209.9 / 12288.0 MiB，`oom=0 oom_kill=0` ✅ |
| 反向 OOM（768 MiB） | 受控拒绝，退出码 ≠ 137，`oom_kill=0` | `freeMB=765 requiredMB=1267`，exit=1 ✅ |
| 算子正确性 | CPU 算子 GTest 全通过 | 18/18 ✅ |
| 数值对齐 | greedy token 序列与 Transformers FP32 逐一致 | 8/8 ✅ |
| 分块一致性 | chunked 与一次性 prefill 的 logits 最大偏差 ≤ 0.25、平均 ≤ 0.02 | 实测 0.0 / 0.0 ✅ |
| 依赖闭包 | 镜像内无任何 GPU 运行时组件 | 扫描为空 ✅ |
| 宿主机服务测试 | 服务层 ctest 全通过 | 53/53 ✅ |
| 多后端接入 | `ENGINE_CUDA` / `ENGINE_ASCEND` / `ENGINE_DCU` / `ENGINE_CPU` 后端接入 | 后端接入 ✅；真机资格仅 CUDA（Jetson）✅，昇腾 / DCU 待目标设备 |
| OpenAI Chat E2E | 非流式 assistant content；SSE content delta + `[DONE]` | 两种模式均 HTTP 200 ✅ |
| 并发 Chat E2E | 4 路并发下 24 个真实文本请求全部成功 | 24/24 HTTP 200 ✅ |
| 多实例注册 | 配置 4 个推理实例时全部完成注册 | 4/4 ✅ |
| 请求扇出 | 真实文本请求分发记录覆盖全部实例（`agent_dispatch_trail.log`） | 26 请求 8/6/5/7 ✅ |
| 择优分发打分逻辑 | 容量打分与同分轮转的单元测试全通过 | 73/73 ✅ |
| **真实负载下的请求扇出** | 请求产生推理负载且覆盖全部实例 | PASS ✅ |
| **逐次 least-loaded 集成判定** | —— | **未验证**（见下） |
| 并发吞吐扩展 | 聚合吞吐随实例数增长，各实例正确性不退化 | 32.94 → 106.59 token/s（81%），4/4 通过 ✅ |
| SSE TTFT（0.5B 资格包） | —— | 正确性已验证；0.5B HTTP TTFT **未单独封签** |
| 7B 内存治理（LLAMA，16 GiB） | `memory.max` 内常驻，`oom=0 oom_kill=0` | serve 实测峰值 ~7.5 GiB / 16 GiB，`oom=0 oom_kill=0` ✅ |
| 7B 反向 OOM（serve + 4 GiB） | 受控拒绝，退出码 ≠ 137，`oom_kill=0` | `modelMB=4466 requiredMB=11044 limitMB=4096`，`docker_oom_killed=false` ✅ |
| 7B HTTP TTFT / decode vs Ollama | 同包络、同 GGUF、公平 ChatML、强制 CPU、破 KV 缓存 | TTFT 395 vs 476 ms；decode 9.75 vs 9.87 tok/s ✅ |
| Jetson Orin NX（T806）商用资格 | Qwen3.5-4B Q8，真机 | Server 385/385；live TTFT≈1.37 s；KQ8≈88 GB/s ✅ |
| 扩展效率拐点（实例数≈核数） | —— | **未测量** |
| 24h 长稳 soak | —— | **未执行** |
| vs 裸 llama.cpp / vLLM / TRT-LLM | —— | **未执行**（`NOT-EXECUTED`） |

### 多实例（0.5B 资格包）：在 CPU 上仿真"多卡节点"的请求分发

生产拓扑是"一个服务实例绑定一张加速卡，调度层在卡之间做集群负载分发"。CPU 体验版没有
物理卡，但服务拓扑不变：配置 N 个推理实例后，进程内启动 N 个彼此独立的服务实例
（每个持有一整套模型），各自向调度层注册。调度层的下游选择只依据各实例发布的容量快照，
与下游是物理卡还是 CPU 实例无关——这正是"体验环境即生产拓扑仿真"的含义。

实测（2026-08-05，8 vCPU / 12 GiB 容器，4 个推理实例）：

- 4 个实例全部完成注册，实际内存占用 3.881 GiB（预算 12 GiB）；
- 1 个非流式探针、1 个 SSE 探针和 24 个并发文本请求均成功推理，
  `agent_dispatch_trail.log` 中 4 个实例均有记录，分布 8/6/5/7，`fanout_verdict=PASS`；
- 非流式 Chat 与 SSE Chat 均返回 HTTP 200，SSE 含 content delta 与 `[DONE]`。

#### 这条证据能证明什么、不能证明什么

**能证明**：调度层确实把产生真实推理负载的请求**扇出到了全部实例**，多实例拓扑真实生效，
且注册、容量发布、文本编解码、推理与分发链路在容器内完整跑通。

**不能证明**：单靠事后分发轨迹，无法重建每次选择瞬间所有实例的容量快照，因此它不构成
“每一次都选择了当时最空闲实例”的精确集成级证明。

**择优打分逻辑的证据来自单元测试**（73 项，含容量打分与同分轮转），见
`agent_services.xml`。差异负载与逐次容量快照的集成验证仍在路线图中。

我们把"扇出"与"择优"分开陈述，不合并计功。

逐请求分发轨迹属于每请求级观测，由构建期统一可观测开关控制：**生产构建缺省关闭**
（编译期剔除，核心分发路径零额外负载），体验版打开，所以证据里能看到完整轨迹。

### 为什么反向门是关键

正向通过只能说明"这次没撞上上限"。反向门把预算压到已知不足的水平（0.5B 资格包：
768 MiB < 所需 1267 MiB；**当前 7B Q4 LLAMA**：serve + 4 GiB < 所需 11044 MiB），
强制服务在真实的资源短缺下做出选择：

- **不合格**：`malloc` 成功 → 首次写页触发缺页 → 内核 OOM killer 介入 → `exit 137`，现场全丢。
- **合格**：冷启动前算出 `requiredMB=1267 > freeMB=765` → 输出账目 → 主动退出（exit=1）。
  （7B 为 `requiredMB=11044 > limitMB=4096` → 主动拒绝，`docker_oom_killed=false`。）

区别不在"是否失败"，而在**失败是否可预测、可解释、可复现**。

## 5. 证据链怎么读

```text
evidence/
  host-gtest/ctest_llm_serving_service.log   宿主机 53/53
  20260805-qwen05b-x86_64-docker/
    cpu_ops.xml / cpu_ops.log                算子 GTest
    qwen2_cpu.xml / qwen2_cpu.log            HF golden
    memory.max / memory.peak.after           cgroup 原始文件（未加工）
    memory.events.after                      OOM 计数，必须全 0
    oom_guard.evidence                       反向门日志
    e2e_request_response.evidence            HTTP 请求/响应原文
    agent_dispatch_trail.log                 每个请求分发到的实例
    agent_load_balance.evidence              实例分布 + 扇出判定
    agent_services.xml                       调度单元测试报告（含择优打分）
    build_identity.evidence                  构建标识 / 镜像 digest / Dockerfile SHA-256
    model_artifact_identity.evidence         权重 SHA-256
    …/20260807-…-docker/comparison/          7B vs Ollama 公平复跑（CPUSET 0-15，随包）
```

Jetson 商用路径证据不在本体验包 `evidence/` 下，而在商用发布线归档
（NDA / 演示请联系商务渠道，见 README）。

关键点：**cgroup 文件是内核原始输出，未经我们加工**。`memory.events.after` 里的
`oom_kill` 计数由内核维护，我们无法伪造。这是整条证据链最难造假的一环，也是最值得你核对的一环。

所有证据绑定同一 build identity、镜像 digest 与模型 artifact digest；换任何一项都必须重新资格。

## 6. 边界声明

- **本版是 CPU 体验版**：不把体验数字写成商用 SLO；7B vs Ollama 仅为同包络可复现对照。
- **Docker 仿真有限**：能仿真资源上限与部署闭包，仿真不了内存带宽、CPU 架构、功耗与热降频。
  **CPU 容器通过 ≠ Jetson 真机通过。**
- **架构限定**：CPU 体验证据为 x86_64 / cgroup v2。框架多后端（CUDA / 昇腾 / 海光 DCU）均已
  接入；Jetson Orin NX（T806）CUDA 路径已有独立真机资格（Qwen3.5-4B Q8），昇腾 / DCU 等
  仍需目标设备真机资格。
- **不外推**：CPU 体验版通过不代表 CUDA / Ascend / DCU 生产版已解除 Release Gate；
  Jetson 数字亦不得与 CPU 7B 表混比。
- **不伪造**：未执行的测试一律标记未执行。本文档中所有 ✅ 均对应证据目录中的原始文件。
