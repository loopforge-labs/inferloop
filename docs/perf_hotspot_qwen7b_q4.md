# Qwen2.5-7B Q4_K_M CPU 性能热点分析（perf）

> 目标：在 8 vCPU / 16 GiB 容器预算下，与 ollama（同一 Q4_K_M GGUF）同口径对比。
> 本文只做**性能热点定位**，不包含任何线程/并发层改动——并发归属上层框架。
> 分析方法：`perf record -F 99 -g` 采样 decode 为主的连续生成窗口（每 token 28 层 dense forward）。

> **范围说明**：本文第 1-6 节是 **ENGINE_CPU 原生算子**时代（LLAMA backend 接入前）的热点定位。
> 当前 7B Q4 体验镜像已切到 LLAMA backend（共享 b9030 llama.cpp/ggml 栈 + hybrid patch），
> 其热点形态见 [第 7 节](#7-llama-backend-时代的热点2026-08-07) 与
> [perf_report](perf_report_qwen7b_q4.md) §20.6。

## 1. 复现条件

| 项 | 值 |
| --- | --- |
| 镜像 | `inferloop-edge-runtime:0.1.2-qwen7b-q4km`（digest `sha256:fef68adf3f91…`） |
| 容器 | `--cpus=8 --memory=16g --memory-swap=16g --privileged`（仅 perf 需要） |
| 模型 | `temp/inferloop-edge-runtime/models/qwen/model.gguf`（Q4_K×169 + Q6_K×29 + F32×141，SHA-256 `7376371b…becab76`） |
| 采样 | `perf record -F 99 -g -p 1`，窗口覆盖 1 次 prefill（14 token）+ 29 次 decode |
| 事件 | `cpu_core/cycles/P`（3,773 samples） |
| 请求 | 固定 prompt，`max_tokens=32`，temperature=0，stream |

原始产物（本机临时目录，已随 temp 清理；复跑方法见
[perf_report](perf_report_qwen7b_q4.md) §20.4/20.6）：`perf-report-flat.txt`（flat）、
`perf-report.txt`（cumulative）、`perf-annotate.txt`（指令级）、`perf-new.data`。

## 2. 顶层热点（flat）

| 占比 | 函数 | 说明 |
| --- | --- | --- |
| 68.97% | `DotQ4KQ8KVnni` | Q4_K 权重 × Q8_K 激活的 AVX-VNNI 点积（q/k/o/gate/up/lm_head） |
| 26.44% | `CpuQuantizedLinear` 自身 | 主体是内联的 `DotQ6KQ8K`（ffn_down/attn_v 为 Q6_K），其余为 `QuantizeQ8K` 与列循环开销 |
| 0.90% | `SampleTopK` | 采样 |
| 0.80% | `PagedAttentionDecode` | 注意力 |
| 0.56% | `SwiGlu` | MLP 激活 |
| 0.37% | `PagedAttentionPrefill` | prefill 注意力（窗口内占比小） |
| 0.27% | `AddRmsNorm` | 残差+归一化 |
| 0.11% | `RopeQK` | RoPE |

调用链（cumulative）：`CCpuOps::Linear` 95.99% ← `CpuQuantizedLinear` ← `DotQ4KQ8KVnni` 69.16%。
结论：**瓶颈完全集中在量化 Linear 的两个点积核函数，合计约 95%**；注意力/采样/归一化均 <1%。

## 3. 指令级分解：DotQ4KQ8KVnni（68.97% 的根因）

对热函数逐指令采样（local period，2,601 samples，见 perf-annotate.txt）。
单 block 内 8 个 group 的循环体（`llm_cpu_quant_ops.cpp:304-345`）：

| 占比 | 指令 | 来源 |
| --- | --- | --- |
| ~21% | `vmovdqa/vextracti128/vpaddd/vphaddd×2/vmovd` | 每个 group 一次完整的**水平归约**（`HorizontalSum32`） |
| ~25% | `jbe/je/jmp`、`movzbl/and/shr/shl` 位操作 | `GetQ4ScaleMinimum` 的 group<4 分支与 6-bit scale 解码（循环未展开，group 是运行时变量） |
| ~16% | `shl/add/mov/cmp` | `(group/2)*32` 偏移、列指针与循环计数 |
| ~7% | `vpand/vpsrlw` | 打包 4-bit 权重解包 |
| ~1.5% | `vmovdqu` | 权重加载 |
| **0~4%** | `vpdpbusd` | 唯一的实际 VNNI 点积指令 |
| ~3% | `imul`（scale×dot、min×sum） | 缩放系数在**标量**里乘 |

即：**真正的乘加指令不足 4%，其余周期花在“每 32 元素就把向量点积水平归约成标量、
再标量乘缩放、再分支解码 scale”的尾处理上**。VNNI 的优势被逐 group 的标量化彻底抵消，
这是单线程 decode 仅 ~1.35 tok/s（ollama 同模型 8 线程 ~7.6 tok/s）的计算侧根因。

## 4. 指令级分解：DotQ6KQ8K（CpuQuantizedLinear 自身 26.44% 的主体）

`CpuQuantizedLinear` 自身段（996 samples）中约 70% 落在内联的 Q6_K 点积循环
（`llm_cpu_quant_ops.cpp:421-451`，ffn_down/attn_v 权重为 Q6_K）：

| 占比 | 指令 | 来源 |
| --- | --- | --- |
| ~17% | `vphaddd`（+`vmovd` 5.7%） | 每 16 元素一次**水平归约**（`DotSigned16`） |
| ~13% | `vmovdqu` | 激活/解码权重加载 |
| ~12% | `vpmaddubsw`+`vpsignb` | 符号点积 |
| ~10% | `mov` 与地址计算 | 列指针、group 偏移 |
| ~8% | `jne/je` | 循环与 scale 分支 |
| ~6% | `movsbl` + `imul` 4.4% | 标量 scale 乘加 |

与 Q4_K 相同的问题形态：decode 后立即水平归约、标量乘缩放、循环未展开。
其余自占时间来自 `QuantizeQ8K`（fp16→fp32 + lrint + 求和，含少量 `libm llrintf32` 调用）与列循环开销。

## 5. 结论与建议（仅算子内核层面，不涉线程）

1. **Q4_K 点积改为“向量累加器保持到 block 结束”**：8 个 group 的 `vpdpbusd` 结果用 8 个
   `__m256i` 累加器保留，scale/min 用向量乘法或延迟到 block 末尾统一缩放，**每个 block 只做一次
   水平归约**，消除 ~21% 的逐 group 归约与 ~3-7% 的标量乘法。
2. **展开 group 循环**（8 次编译期常量下标）：`GetQ4ScaleMinimum` 的 `group<4` 分支变为编译期
   常量折叠，消除 ~25% 的 scale 解码分支与 ~16% 的地址计算（`(group/2)*32` 退化为常量偏移）。
3. **Q6_K 点积同构改造**：decode 出的 32 字节保持向量，两段 16 元素点积用独立累加器，
   block 末尾一次归约；scale 查表或向量化。
4. **QuantizeQ8K**：`lrint` 可用 `_mm256_cvtepi32_ps`+舍入序列替代 libm 调用（当前占比小，优先级低）。
5. 单实例性能上限的其余部分（每 token 约 4.5 GB 权重读取 × 28 层 + lm_head）受 DRAM 带宽约束，
   算子优化后应在 ~8-11 tok/s 量级触及带宽墙；再往上需要并行/批量，属上层框架范畴。

## 6. 与 ollama 的差距归因（供上层框架参考）

同一模型、同 8 vCPU 预算：inferloop 单线程 1.35 tok/s / TTFT 14.4 s；
ollama（llama.cpp 8 线程）7.63 tok/s / TTFT 204 ms。
差距主体（~5.6×）来自单线程 vs 8 线程，而非内核本身；内核侧上述 1-3 项可在单线程下
再争取 1.5-2.5×。线程化路径已明确为上层框架职责，本文不展开。

> **第三轮追加（2026-08-05 晚）**：perf 热点本身不变，但用 rows=9 × 74 blocks 真实权重
> 复现时发现第二轮新增的 Q4_K **batch** 内核缺失最终 hsum 归约，prefill 输出全零
> （decode 的单行内核与 Q6_K batch 不受影响）。已修复并新增回归单测（20/20 PASS），
> 详见 [性能优化报告](perf_report_qwen7b_q4.md) 第 8 节。第三轮还实测了「batch 内列分块
> cache blocking」prefill 深化，位匹配但性能倒挂 40×，已回退；报告第 6 节已更新建议。
>
> **落地情况（2026-08-05，两轮）**：
> 第一轮实现第 5 节建议 1-3——算子级多线程（输出列切片）、Q4_K/Q6_K 点积向量累加器 +
> 全展开 + 软件预取、`Q4KBlockScaledMinimum` 向量化。
> 第二轮实现 **prefill 批内权重复用**（`DotQ4KQ8KVnniBatch`/`DotQ6KQ8KBatch`，block-outer
> 内核，权重解包/scale 解码跨行复用）与 **Q6_K decode 双 block 软件流水线 + prefetch**。
> 同一 comparison 口径：TTFT 1444.8 → 1010.5 ms（1.43×）、decode 5.53 → 5.72 tok/s；
> ollama 0.11.4 同条件 141.7 ms / 8.17 tok/s。剩余差距主体转为 **prefill 批处理粒度与
> 带宽利用（TTFT 7.1×）** 与 **DRAM 延迟/频率墙（decode 1.43×）**，详见
> [性能优化报告](perf_report_qwen7b_q4.md)。

## 7. LLAMA backend 时代的热点（2026-08-07）

接入 LLAMA backend（ggml b9030 + hybrid patch）后，热点整体搬到 llama.cpp/ggml 内核。
以下为 hybrid patch 下 **prefill 22 token（pp22）窗口**的 `perf record` 实测
（8 线程、CPUSET 0-15，`cpu_core/cycles/P`，23K samples，`perf report --sort=symbol`）：

| 占比 | 函数 | 说明 |
| --- | --- | --- |
| 44.49% | `ggml_gemm_q4_K_8x8_q8_K` | prefill 的 Q4_K 8x8 repack GEMM（batch 内核，保留 repack 路径） |
| 17.64% | `ggml_vec_dot_q6_K_q8_K` | Q6_K 在 x86 无 repack traits，29 个 Q6_K 张量（ffn_down×14、attn_v×18、output）pp 走经典 vec_dot |
| 16.16% | `ggml_vec_dot_q4_K_q8_K` | decode 切回经典 vec_dot 的 Q4_K 点积（M≤3 分支） |

合计约 78%，其余为 ggml 调度/ROPE/激活等杂项（各 <1%）。结论：

1. prefill 的 Q4_K 8x8 repack GEMM 仍是 TTFT 主杠杆（44.5%）；Q6_K 无 x86 repack 变体
   是下一个明确优化目标（补齐后 prefill 预计再提 ~10%）。
2. decode 侧 Q4_K/Q6_K 已与 ollama 同走经典 `vec_dot`，这正是 hybrid patch 后
   llama-bench tg32 9.33 → 9.80-9.84 的来源，不再是最热点。

完整优化叙事见 [性能优化报告](perf_report_qwen7b_q4.md) §20。
