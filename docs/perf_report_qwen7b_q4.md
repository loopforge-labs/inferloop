# Qwen2.5-7B Q4_K_M CPU 性能优化报告（线程池 + 量化内核 + prefill 批处理 + 正确性修复）

> 目标：InferLoop 的 CPU 推理在 **8 vCPU / 16 GiB** 容器预算下，
> 与 ollama（同一 Q4_K_M GGUF、`num_thread=8`）同配置对比，并优化。
> 本文记录：诊断 → 已落地改动 → 实测数据 → 剩余差距根因 → 后续建议。
> 热点定位过程见 [perf_hotspot_qwen7b_q4.md](perf_hotspot_qwen7b_q4.md)。
>
> **证据说明**：本文引用的历史 evidence 目录（20260805 / 20260806 等）归档于内部
> 证据库；本仓库随包证据为 `evidence/20260807-qwen25-7b-q4km-x86_64-docker/`。

## 1. 结论摘要（截至 2026-08-07 第十五轮）

> **第十五轮（2026-08-07）**：ggml b9030 **hybrid patch**——decode（M≤3）切回经典
> `vec_dot`（在 repack 缓冲后保留原始权重副本），prefill 保留 8x8 repack GEMM。
> llama-bench tg32 9.33 → **9.80-9.84**，pp22 60.09 → **58.6-59.5**（≈无损）。
> Docker 同 envelope（CPUSET 0-15、强制 CPU）：InferLoop TTFT **395 vs 476 ms**
> （领先 ~17%），decode **9.75 vs 9.87 tok/s**（本回合基本持平）。详见 [§20](#20-第十五轮ggml-b9030-hybrid-patchdecode-经典-vec_dot--prefill-8x8-repack)。
>
> **第十四轮**：按优化分析报告调整 CPU 拓扑——**默认单实例**（`cpu_device_count=1`）+
> `INFERLOOP_CPU_OP_THREADS` 算子池并行（对齐 llama.cpp `n_threads`）；多副本需
> `INFERLOOP_CPU_ALLOW_MULTI_INSTANCE=1`。战略路径改为接入现有 **LLAMA backend**
> （见 [§19](#19-第十四轮cpu-单实例拓扑--llama-backend-路线)）。单核算术继续投入
> ROI 已不足（Amdahl：Linear 归零仍剩 ~265 ms）。

- **生产默认（ENGINE_CPU）**：1× Reactor/模型 + op pool 8 线程；TTFT **~783** / decode **~5.5**。
- **同包络 ollama（第十四轮后同条件）**：早期 ENGINE_CPU 对照 TTFT ~783 vs ollama ~150（约 5.2×），
  其中 **~5× 来自 ENGINE_CPU 算子路径的 prefill 列批处理缺陷**（见下），非 llama.cpp 差距。
- **下一刀（已落地，第十五轮）**：InferLoop HTTP/调度壳 + llama.cpp 图执行（LLAMA backend，
  共享 b9030 栈）+ hybrid patch；与 ollama 0.11.4 公平对照（CPUSET 0-15、强制 CPU、逐轮不同
  prompt 打破 KV 缓存）TTFT **395 vs 476 ms**（领先 ~17%），decode **9.75 vs 9.87 tok/s**
  （基本持平）。详见 §20。

> ⚠️ **2026-08-06 修正**：早期对比显示 ollama TTFT ~144 ms（约 5× 差距），经复测是 **Ollama 跨请求
> KV 缓存命中**——warmup 后同 prompt 复测，`prompt_eval_duration` 仅 ~100 ms（非真实 prefill）。
> 同容器用全新 prompt 实测 Ollama 真实 prefill ~440-600 ms（约 50 tok/s），与 InferLoop LLAMA backend
> 同一量级。另：InferLoop 当前 LLAMA backend 使用 **b9030**（2025-07）共享栈，Ollama 0.11.4 内嵌
> llama.cpp 为 **de4c07f93**（2025-05）+ 少量 patch；实测 b9030 prefill（~58.5 tok/s）快于 de4c07f93
> （~51.7 tok/s），无需为对齐 ollama 而降级 llama.cpp。

## 2. 诊断（附件结论）→ 落地对应

| 附件诊断 | 落地 |
| --- | --- |
| 单 token forward 里 3584×18944 的 Q4_K matmul 应像 llama.cpp 一样切 N 份多线程算 | `llm_cpu_thread_pool.{h,cpp}`：每 `ILlmOps` 实例一个持久线程池，`CpuQuantizedLinear`/F16 `Linear` 按输出列 `ParallelFor`；结果与串行逐位一致 |
| 线程池唤醒只能让 1 个 worker 参与（首醒者清标志），配置 8 线程实际只有 2 线程 | 改为 generation counter 唤醒，验证 8/8 worker 真实参与；新增回归单测 |
| Q4_K 点积逐 group 水平归约、scale 标量乘、循环未展开是 21-25% 周期 | `DotQ4KQ8KVnni` 重写：8 个 `vpdpbusd` 累加器保持到 block 尾，8-group 与 6-bit scale 解码全展开，4 路独立 float 结果链，2-block 软件预取 |
| Q4_K 的 min×sum 项（18.9%）与列 worker 调用链（29%） | `Q4KBlockScaledMinimum` 向量化（`vpmaddwd`+`vpmulld` 一次归约）并 `always_inline`；新增 avxvnni 专用列 worker，整链内联、消除逐列分支 |
| Q6_K 同形态问题 | `DotQ6KQ8K`：两个 `__m128i` int32 累加器跨 block 保持，block 尾一次归约 |
| prefill 每行重读全部权重（微基准 20 行 = 20× 单行耗时） | **`DotQ4KQ8KVnniBatch` / `DotQ6KQ8KBatch`：block-outer 批处理内核，权重解包、6-bit scale/min 解码跨行只做一次；列 worker 按 `rows>1` 走 batch 路径** |
| Q6_K decode 每 block 一次 decode + 点积，内存延迟暴露 | **`DotQ6KQ8K` 双 block 软件流水线 + `_mm_prefetch(T0)`** |

## 3. 实测数据

第一轮（早期会话，频率波动大，仅作历史）：

| 阶段 | TTFT (ms) | decode (tok/s) | 说明 |
| --- | --- | --- | --- |
| 基线（改前） | 14374 | 1.36 | 单线程，逐 group 归约内核 |
| 线程池修复（8 线程真实参与） | 7073 | 2.70 | 位一致，19/19 单测 + HF golden PASS |
| + 内核微优化（min 向量化/内联） | 7054 | 2.71 | 单测全绿 |

第二轮（bug 态，仅作历史；当时 prefill batch 输出全零，耗时主体照常执行）：

| 项 | 改前 | 改后（bug 态） | 收益 |
| --- | --- | --- | --- |
| inferloop TTFT | 1444.8 ms | 1010.5 ms | 1.43× |
| inferloop decode | 5.53 tok/s | 5.72 tok/s | ~3%（decode 非本轮重点） |
| prefill 微基准（两主层合计） | 1184 ms | 682 ms | 1.74× |

第三轮复测（修复后，`evidence/.../comparison/` 同一脚本、同包络、输出正确）：

| 项 | 第三轮实测 |
| --- | --- |
| inferloop TTFT (median, 3 runs) | **863.6 ms**（845.5 / 863.6 / 871.9） |
| inferloop decode (median, 3 runs) | **5.67 tok/s**（5.585 / 5.695 / 5.669） |
| inferloop wall / completion_tokens | 5979 ms / 29（提前 EOS，三轮文本逐字一致） |
| ollama TTFT / decode | 147.5 ms / 7.97 tok/s（144.5-150.1 / 7.93-8.12） |
| ollama wall / completion_tokens | 4037 ms / 32 |

数据源：`evidence/20260805-qwen25-7b-q4km-x86_64-docker/comparison/`
（`inferloop.json` / `ollama.json`，warmup 1 + measured 3，同 prompt，`max_tokens=32`）。

## 4. 第二轮改动详情

改在 `engine/ops/cpu/llm_cpu_quant_ops.cpp`：

1. **`DotQ4KQ8KVnniBatch` / `DotQ6KQ8KBatch`（prefill，rows>1）**：
   block-outer 循环，每个权重 block 的 quants 解包、6-bit scale/min 解码只做一次，
   然后对整批激活行复用；每行的内层仍保持原 `vpdpbusd` 链与 block 序 float 累加，
   与逐行调用参考内核逐位一致。
2. **`ComputeQuantizedColumnBatchVnni` + `SQuantizedColumnWork.rows`**：
   dispatch 处 `rows>1` 走 batch 列 worker，`rows==1`（decode）走原单行内核。
3. **`DotQ6KQ8K` decode 双 block 软件流水线**：两 block 独立 decode/点积链 + `_mm_prefetch(T0)`，
   让 OoO 引擎把第二 block 的权重加载与第一 block 的 ALU 重叠；每 block 算术不变。
4. **debug 自检**（仅 `INFERLOOP_CPU_DEBUG_QUANT_LINEAR=1` 激活，生产零开销）：
   batch 结果与逐行参考内核对比，输出 `bit-exact n/N maxDiff`。

正确性（修复前状态，作历史）：

- `test_llm_gpu_serving_cpu_ops` **19/19 PASS**（但当时没有覆盖 `rows>1` Q4_K batch 的
  数值断言——这正是第三轮补上的回归缺口）。
- debug 自检在缺 hsum 时输出 `bit-exact 0/170496 maxDiff≈13`（见旧容器日志）；修复后
  真实权重验证见第 8 节。
- 第二轮「采样中途分叉 29 vs 32 token」实际是 batch 输出全零的 bug 表现之一，不是
  ≤2 ULP 噪声；修复后对比见第 3 节复测表（输出长度与内容应与 ollama 一致）。

## 5. 剩余差距根因

### 5.1 TTFT 5.85×：批处理粒度与带宽利用（主体已消除 20× 重读）

- 改前：prefill 每 token 行重读全部权重（20 行 ≈ 20× 单行，20-token prompt ≈ 90 GB 读取）。
- 改后：batch 内核每层权重只读一遍，两主层合计 1184 → 682 ms，TTFT 1.43×。
- 剩余：列切片调度下每列独立读自己的权重切片（跨列无 L2 复用）；激活逐行重复量化 Q8_K；
  每行结果仍是标量 float 累加；批内未做 cache blocking（L2 驻留 tile 分块）。
  llama.cpp 的 prefill 是 mmq 批 GEMM：更大 block tile、量化域内向量累加、激活只量化一次。

### 5.2 decode 1.41×：DRAM 延迟 + 频率墙

- Q4_K 内核 8 线程有效 ~12-15 GB/s，纯流式读同机可达 42 GB/s；llama.cpp 同类内核约
  ~30 GB/s。差距是延迟隐藏（更多并发读、更大的预取距离），不是算力。
- 本机 i9-13900 在 performance governor 下仍有多数核负载时锁 800 MHz-3 GHz，只部分核
  跑到 5.3 GHz。此墙对两引擎同生效（ollama 各轮 5.3-8.8 tok/s 波动即源于此）。

## 6. 建议（按收益/风险排序）

1. **prefill 再深化——列分块 cache blocking 已实测并回退**：第三轮试过
   `ComputeQuantizedColumnTileBatchVnni`（每 tile 64 列、L1 驻留 Q8 激活、8 路 `__m256`
   累加器），位匹配单列 batch 后实测**每层 ~355 ms vs 原 ~2.5 ms（倒挂 40×）**：全量
   `__m256` 数组溢出到栈、寄存器压力反噬。结论：当前代码结构下靠列分块不划算。
   **真正方向是 decode 内核的延迟隐藏（见 2）与量化域内向量累加**，prefill 的
   Q8 激活批量化（一次量化、多列复用）可作为低风险小步。
2. **decode 延迟隐藏**：加大每线程并发读（多 column 交错）、预取距离拉长、跨列共享
   L2 tile；目标 ~20-25 GB/s（对应 ~10+ tok/s）。
3. **频率环境**：跑分机需固定高频（BIOS/`cpupower` 持久化），否则双引擎数字都会漂移；
   报告以中位数+3 次实测为准。
4. **对比口径**：单请求比 TTFT/decode（同配置），并发比聚合吞吐（多实例），分开记录；
   复现时固定 temperature=0 与同一 prompt；输出正确性先验证（非空、长度一致）再比速度。
5. **回归闸**：新增 `QuantizedLinearBatchRows9MatchesPerRowReference` 单测（构造 Q4_K
   batch，断言输出非零且与逐行参考误差 <0.02）——该测试在缺失 hsum 时必红；
   `INFERLOOP_CPU_DEBUG_QUANT_VERIFY` 保留为内核改动的逐位对比闸。

## 7. 正确性验证汇总

- `test_llm_gpu_serving_cpu_ops`：**20/20 PASS**（第三轮新增 Q4_K batch 数值回归单测）。
- `test_llm_gpu_serving_qwen2_cpu`（HF golden）：**PASS**。
- 真实权重验证（`temp/bench-after/repro/`，repro3：rows=9 × 74 blocks × 多列，
  引擎 GGUF loader 直接加载 `model.gguf` 全部 28 个 `ffn_down`）：
  Q4_K 逐层 99.13%–99.83% 位一致、maxDiff ≤ 4 ULP；Q6_K 99.74%–100% 位一致、
  maxDiff ≤ 3 ULP；引擎 `CpuQuantizedLinear` 路径 99.45% 位一致、无 >0.1 大差异。
- 并行/串行输出逐位一致（并行路径每输出元素恰好一个线程计算）。
- `build.sh` 资格：`result=PASS`（含 OOM guard、并发、SSE 资格）。

## 8. 第三轮：Q4_K batch 内核缺失最终归约的修复

**现象**：`rows=9` 复现程序（真实 `ffn_down` 权重、74 blocks/row、多列采样）对比 fp16
输出时发现 prefill batch 结果**全为零**（fp16 0x0000，位一致 0/32256，maxDiff≈12）。

**根因**：`DotQ4KQ8KVnniBatch`（`llm_cpu_quant_ops.cpp`）把每个 block 的 8-lane float
累加器保留在 `acc[row]`，循环结束后**缺少**

```cpp
for (std::int64_t row = 0; row < rows; ++row)
    results[row] += HorizontalSumFloat8(acc[row]);
```

的最终归约（Q6_K batch 内核本就有该尾段，所以只有 Q4_K prefill 受影响；decode 的
`rows==1` 走单行内核不受影响）。`results` 起始为 0，缺失归约 ⇒ 输出恒 0。

**修复与验证**：

- 在 Q4 batch 函数尾部补上 hsum 归约（约 703 行），行为与函数头注释一致
  （“single hsum happens at the end”）。
- 新增回归单测 `QuantizedLinearBatchRows9MatchesPerRowReference`：构造 9 行 × 2 列 ×
  每行 2 个 Q4_K block 的手工权重，断言输出非零且与逐行参考误差 < 0.02；
  已实测**移除 hsum 后该测试必红**（20 项单测全绿，共 20/20）。
- 真实权重复现 `repro3`（rows=9 × 74 blocks × 多列，fp16 输出逐位对比）：
  Q4_K 位一致 ≥99.13%、maxDiff ≤ 4 ULP；Q6_K 位一致 ≥99.74%、maxDiff ≤ 3 ULP；
  无任何 >0.1 的大差异（输出见 `temp/bench-after/repro/repro3-rows9-74blocks-multicol.txt`）。

## 9. 第四轮：decode 延迟隐藏与 tile 尝试

按第 6 节建议实施，同包络复测：

| 尝试 | TTFT / decode | 结论 |
| --- | --- | --- |
| 4 列轻量 tile（按行重解包权重） | 864.9 / 5.13 | decode 变差；TTFT 无收益 |
| ggml 风格 Q4_K decode + 轻量 tile | 1207 / 5.57 | TTFT 明显回退（每行重解包） |
| 回退：batch prefill + ggml 风格 decode | **865.5 / 5.62** | 回到第三轮水平 |

保留的代码改动：

- `DotQ4KQ8KVnni`：对齐 `ggml_vec_dot_q4_K_q8_K`（跨 block `__m256` float 累加、
  scale shuffle + `maddubs`/`madd`、深 `_mm_prefetch`）。
- Prefill 仍走 `DotQ4KQ8KVnniBatch` / `DotQ6KQ8KBatch`（权重解包一次/block）。
- 回归单测 `QuantizedLinearBatchRows9MatchesPerRowReference` 扩到 5 列（覆盖 4 宽
  tile 余数场景的历史意图；当前仍走单列 batch）。
- `test_llm_gpu_serving_cpu_ops`：**20/20 PASS**。

debug 观测（`INFERLOOP_CPU_DEBUG_QUANT_LINEAR=1`，22-token chat prefill）：

- 权重已按层只读一遍；但列切片下每个激活 block 仍被重读 ~N_cols 次。
- 单层 `3584→18944` Q4 ~4.5 ms、`18944→3584` Q6 ~7 ms → 28 层 Linear ≈ 560 ms，
  与 TTFT 865 ms 同量级，瓶颈仍在量化 GEMM/GEMV，不在 serving 框架。

**否定结论**：在未交错重排权重的前提下，栈上多列 tile（无论 4 还是 64）无法把有效
带宽从 ~12-15 GB/s 拉到 llama.cpp 的 ~30 GB/s，也无法把 TTFT 从 ~860 ms 打到 ~150 ms。
下一轮必须做 **Q4_Kx8 交错布局 + 配套内核**，或直接挂 ggml `mul_mat`。

## 10. 第五轮：Q4_Kx8 交错主线

按第四轮结论实施 ggml `block_q4_Kx8` / `gemv_q4_K_8x8_q8_K` 同构路径（MIT llama.cpp）。

### 落地

| 组件 | 路径 |
| --- | --- |
| 布局 + pack | `llm_cpu_quant_repack.{h,cpp}`：`SBlockQ4Kx8`（1152 B）、`RepackQ4KToX8`、`GetOrCreateQ4Kx8Repack` |
| 内核 | AVX2 `GemmQ4Kx8Q8KTiles`（port `ggml_gemv_q4_K_8x8_q8_K`）+ generic 回退 |
| 接线 | `CpuQuantizedLinear`：`rows==1` 默认走交错；按 tile `ParallelFor`；fused fp16 |
| 开关 | 默认开；`INFERLOOP_CPU_Q4KX8=0` 或 `DISABLE_Q4KX8=1` 关；`Q4KX8_VNNI=1` 实验解交错 VNNI |
| 单测 | `QuantizedLinearQ4Kx8MatchesColumnPath`（decode 对齐列路径；prefill 不受影响） |

### 宿主微基准（8 线程，unit Q4_K，`Q4KX8` 开）

| 形状 | 列 VNNI (ms) | Q4_Kx8 (ms) | 倍率 |
| --- | --- | --- | --- |
| decode 3584×3584 | 0.30 | 0.22 | 1.39× |
| decode gate/up 18944×3584 | 1.15 | 1.19 | 0.97× |
| decode down 3584×18944 | 1.15 | 1.01 | 1.14× |
| prefill22（若强制 x8） | 1.2–5.5 | 1.6–7.0 | **0.74–0.79×** |

因此 **prefill 不走交错**，保留 `DotQ4KQ8KVnniBatch`。

### 同包络（8 vCPU / 16 GiB）

- 默认（未开 Q4_Kx8）：TTFT / decode 与第四轮同量级（~860 ms / ~5.6 tok/s）。
- `INFERLOOP_CPU_Q4KX8=1`：TTFT ~859 ms，decode ~5.37 tok/s（**未稳赢**）；证据目录
  `temp/inferloop-edge-runtime/evidence/20260805-q4kx8-decode/comparison/`
  （ollama 侧因容器收尾失败未跑完，数字沿用既有 149 / 8.08）。

### 为何先 opt-in

1. 全模型 decode 尚未稳定超过列 VNNI（AVX2 maddubs 路径 vs `vpdpbusd`）。
2. Heap 交错副本 ≈ 额外一份 Q4_K 常驻；16 GiB 包络偏紧（加载期 remapping 前不默认开）。
3. Prefill 仍缺 weight-outer 交错 GEMM；强行 x8 会拉高 TTFT。

### 主线后续（仍是 native + Q4_Kx8）

1. 交错布局上的 VNNI/更强 GEMV → decode 默认开启；
2. ggml 风格 interleaved GEMM（激活侧 q8_Kx4 或 weight-outer SIMD）→ 吃 TTFT；
3. GGUF 加载期直接写成交错并释放 column-major → 去掉双份内存。

## 11. 第六轮：fused fp16 与 VNNI 尝试

### 改动

| 项 | 结果 |
| --- | --- |
| `GemvQ4Kx8Q8KTilesHalf` | tile 内直接写 fp16（+可选 bias），去掉整行 fp32 scratch |
| deinterleave + `vpdpbusd` VNNI | **否决**：宿主微基准 decode 0.78–0.91×（解交错主导） |
| 保留 ggml AVX2 交错 GEMV | 生产默认路径；`INFERLOOP_CPU_Q4KX8_VNNI=1` 可实验 VNNI |
| decode 默认开 | `Q4Kx8PathEnabled()` 默认 true；`Q4KX8=0` / `DISABLE_Q4KX8=1` 回退 |

### 宿主微基准（8 线程，AVX2 x8 + fused，相对列 VNNI）

| 形状 | speedup |
| --- | --- |
| decode attn-like | **1.15×** |
| decode gate/up | **1.09×** |
| decode down | 1.00× |
| prefill22（仍走列 batch） | ~1.0×（噪声） |

### 结论

- 解交错再 VNNI 不是正确形状；需要 **保持交错的 VNNI/GEMM**（ggml 激活侧 repack）。
- fused fp16 + AVX2 x8 已够让 decode **默认开启**；TTFT 主线仍是 prefill GEMM + 加载期 remapping。

## 12. 第七轮：eager pack 与 prefill x8

### 改动

| 项 | 说明 |
| --- | --- |
| `WarmQ4Kx8Repacks` / `EstimateQ4Kx8RepackBytes` | 跳过 embd；与 decode 默认开同源 env（`Q4KX8=0` / `DISABLE` 时为 0） |
| `CQwen2EngineModel::Load` | CPU GGUF 成功后 eager pack；`CheckCpuLoadBudget` 计入 `q4kx8MB` |
| prefill x8 | `rows>1` 且 `INFERLOOP_CPU_Q4KX8_PREFILL=1` 走 `GemmQ4Kx8Q8KTiles` |
| 单测 | `QuantizedLinearQ4Kx8MatchesColumnPath` 覆盖 prefill-x8 对齐 |

### 宿主微基准（8 线程，unit Q4_K）

| 形状 | 列 VNNI (ms) | x8 默认 (ms) | x8+PREFILL (ms) | PREFILL 倍率 |
| --- | --- | --- | --- | --- |
| decode attn | 0.27 | 0.26 | 0.25 | ~1.06× |
| decode gate | 0.78 | 0.92 | 1.47 | 0.53×（噪声/污染） |
| prefill22 attn | 1.25 | 1.23 | 1.39 | **0.90×** |
| prefill22 gate | 4.18 | 4.52 | 5.56 | **0.75×** |
| prefill22 down | 5.17 | 5.61 | 6.50 | **0.79×** |

结论：**AVX2 weight-outer 交错 GEMM 尚不能默认开 prefill**；开关保留供后续内核对照。
eager pack 不改稳态算子吞吐，只把首 token 的 pack 移出 TTFT。

### 同包络（8 vCPU / 16 GiB，第七轮）

| 引擎 | TTFT (ms, median) | decode (tok/s, median) |
| --- | --- | --- |
| inferloop | 879.7 | 5.41 |
| ollama 0.11.4 | 140.2 | 8.33 |

证据：`temp/inferloop-edge-runtime/evidence/20260806-qwen25-7b-q4km-x86_64-docker/comparison/`。
对比脚本在 `/v1/models` ready 后增加 5s settle，避免 reactor/monitor 注册竞态导致首请求挂死（SDP hard-exit 86）。

### 环境变量（汇总）

| 变量 | 默认 | 作用 |
| --- | --- | --- |
| （无） | decode x8 开 | AVX2 交错 GEMV + fused fp16 |
| `INFERLOOP_CPU_Q4KX8=0` / `DISABLE_Q4KX8=1` | — | 关 x8（含 warm/admission） |
| `INFERLOOP_CPU_Q4KX8_PREFILL=1` | 关 | prefill 走 Q8_Kx4（零填充对齐 4 行）+ fused fp16 |
| `INFERLOOP_CPU_Q4KX8_Q8X4=0` | 随 PREFILL 开 | `=0` 时 weight-outer x8 |
| `INFERLOOP_CPU_Q4KX8_OUTER=0` | 开（随 Gemm rows>1） | `=0` 强制 row-inner；已修 permute-after-sub |
| `INFERLOOP_CPU_Q4KX8_RELEASE_SRC=0` | 随 PREFILL 开 | `=0` 时不 DONTNEED mmap 源页 |
| `INFERLOOP_CPU_Q8_CACHE=0` | 开 | `=0` 关闭 q/k/v、gate/up 的 Q8 激活复用 |
| `INFERLOOP_CPU_Q4KX8_VNNI=1` | 关 | 实验解交错 VNNI（已知更慢） |

## 13. 第八轮：weight-outer prefill

### 改动

| 项 | 说明 |
| --- | --- |
| `GemmQ4Kx8Q8KAvx2TilesWeightOuter` | tile → 4-row 组 → block；权重 unpack 一次服务最多 4 行 |
| 调度 | `GemmQ4Kx8Q8KTiles`：`rows>1` 走 weight-outer；`rows==1` 仍用原 GEMV |
| 开关 | `INFERLOOP_CPU_Q4KX8_PREFILL=1` opt-in（包络未默认开） |

### 宿主微基准（8 线程；相对列 VNNI）

| 形状 | 列 VNNI | 旧 x8 prefill（row-inner） | weight-outer | 倍率 |
| --- | --- | --- | --- | --- |
| prefill22 attn | 1.27 | ~0.90× | **1.05** | **1.21×** |
| prefill22 gate | 4.10 | ~0.75× | **3.83** | **1.07×** |
| prefill22 down | 5.21 | ~0.79× | **4.46** | **1.17×** |

### 同包络（强制默认开 prefill x8 时）

| 引擎 | TTFT | decode |
| --- | --- | --- |
| inferloop（第七轮基线） | 879.7 | 5.41 |
| inferloop（第八轮 prefill 全开） | **943.8** | 5.30 |
| ollama | 149.9 | 7.79 |

结论：算子级赢 ≠ 全模型赢。Q4_K_M 含大量 Q6_K；双份 Q4 堆缓存 + x8 prefill 可能挤占 L2/带宽。生产默认仍回退列 batch；内核保留供 `PREFILL=1` 与后续 Q8_Kx4 对照。

### 下一步

1. ~~移植 ggml `Q8_Kx4`~~（见 §15）；
2. 同包络 `PREFILL=1` A/B；加载期 remap 降 RSS 后再试默认开。

## 14. 第九轮：TTFT 分层计时（Q4 vs Q6）

同包络容器、`INFERLOOP_CPU_DEBUG_QUANT_LINEAR=1`、标准 chat prompt（~22 tok prefill）+ 8 decode：

| 阶段 | Q4_K (ms) | Q6_K (ms) | 合计 | Q4 占比 |
| --- | --- | --- | --- | --- |
| prefill Linear | **417.8** | 99.8 | 517.6 | **81%** |
| decode Linear（8 tok） | 939.2 | 310.1 | 1249.3 | 75% |

Prefill 热点形状（累计 ms）：

| shape (rows×cols) | dtype | ms |
| --- | --- | --- |
| 22×18944 | Q4_K（gate/up） | **250.5** |
| 22×3584 | Q4_K（attn） | 144.3 |
| 22×3584 | Q6_K（down） | 91.7 |
| 22×512 | Q4/Q6 | ~31 |

### 含义

1. **Q4_Kx8 prefill 仍是 TTFT 主杠杆**（81%）；不是「Q6 吃光所以 Q4 优化无意义」。
2. gate/up **22×18944** 单形状 ≈ TTFT 的 250/880 ≈ **28%**；此处微基准 weight-outer 仅 ~1.07–1.15×，包络级收益被其它开销淹没或反超。
3. 试过 **8-row** weight-outer：宿主微基准更好；当前代码 `kRowGroup=8`（host stress 通过），包络仍以 `PREFILL=1` 选开。
4. **Q8_Kx4** 已落地（见 §15）；完整 Linear 路径尚未超越 weight-outer，故 `Q8X4` 仍 opt-in。

## 15. 第十轮：`Q8_Kx4` + `gemm_q4_K_8x8_q8_K`

### 改动

| 项 | 说明 |
| --- | --- |
| `SBlockQ8Kx4` / `QuantizeQ8Kx4FromHalf` | ggml 布局；fp16 直量化 |
| `GemmQ4Kx8Q8Kx4Avx2Tiles` | ggml AVX2 4×8；非 4 倍数零填充对齐 |
| weight-outer | 已修 dmin store；`Q8X4=0` 时走 outer；`OUTER=0` 强制 row-inner |
| 接线 | `PREFILL=1` → Q8x4+pad；`Q8X4=0` → weight-outer x8 |

### 正确性

| 路径 | 随机 Q4（含 dmin） | 包络文本 |
| --- | --- | --- |
| Q8x4 + pad | maxdiff ≤ 5e-4 | 正常 |
| weight-outer（修后） | maxdiff ≤ 5e-4 | 正常 |
| weight-outer（修前） | **~0.9** | 乱码 `H. A. A.…` |
| 列 VNNI / decode x8 | OK | 正常 |

**weight-outer bug**：store 写成 `permute(acc − min)`，应为 ggml/decode 的 `permute(acc) − min`；非零 `dmin` 时炸，`dmin=0` 时被掩盖。

### 同包络 A/B（8 vCPU / 16 GiB，标准 prompt；每轮冷启动 1 次 stream，`--warmup 0`）

| 配置 | TTFT median | decode tok/s | 文本 |
| --- | --- | --- | --- |
| baseline（decode x8，prefill 列） | **856.7** | 5.50 | OK |
| `PREFILL=1 Q8X4=0`（修后 weight-outer） | **1062.4**（+24%） | 5.37 | OK |
| `PREFILL=1`（Q8x4+pad） | **1078.1**（+26%） | 5.19 | OK |
| ollama（历史） | ~150 | ~7.8 | — |

宿主微基准（gate 22×18944）：outer ≈ 列路径（~0.98–1.01×）；q8x4 ≈ 0.93×。包络级仍被量化激活/其它层淹没。

### 含义

1. outer dmin **已修且包络文本正确**，但 TTFT 仍明显差于列路径 → `PREFILL` 继续 opt-in。
2. Q8x4 与 outer 同量级偏慢；生产默认仍是 decode x8 + prefill 列。
3. 见 §16：去掉整幅 fp32 中转后 `PREFILL=1` 从 ~1078→~933；仍略慢于列路径。

## 16. 第十一轮：fused fp16 prefill + mmap DONTNEED

### 改动

| 项 | 说明 |
| --- | --- |
| tile fused fp16 | prefill 不再分配 `rows×cols` fp32，也不再串行 `FloatToHalf`；每 tile `alloca` 后写回 |
| `MADV_DONTNEED` | `PREFILL=1` 且未设 `RELEASE_SRC=0` 时，warm-pack 后释放各 Q4 矩阵**独占内页**（不碰与邻接 tensor 共享的首尾页） |
| `PREFILL` | **仍 opt-in**（列路径更快） |

### 同包络 A/B（冷启动 1 stream×3，`--warmup 0`）

| 配置 | TTFT median | decode | 文本 |
| --- | --- | --- | --- |
| `PREFILL=0`（列） | **907.2** | 5.47 | OK |
| 默认尝试：`PREFILL` 默认开 + release | 932.5 | 5.38 | OK |
| `PREFILL` 开 + `RELEASE_SRC=0` | 939.5 | 5.39 | OK |
| 修前 `PREFILL=1` Q8x4（§15） | ~1078 | ~5.2 | OK |

### 含义

1. **去掉整幅 fp32 中转**是主收益（~1078→~933）；release 相对 no-release 几乎无差。
2. 列路径仍最好 → 生产默认 `PREFILL` 关；`PREFILL=1` 时自动 DONTNEED。
3. 下一刀：对齐 ollama/llama.cpp 的 Q4 prefill 吞吐（列路径本身），或加载期真正 remap 指针（非仅 DONTNEED）。

## 17. 第十二轮：列路径 ggml batch + Q8 block-major

### 改动

| 项 | 说明 |
| --- | --- |
| `DotQ4KQ8KVnniBatch` | 对齐 decode/`ggml_vec_dot_q4_K_q8_K`：scale shuffle + `maddubs`/`madd`，去掉 `dpbusd+mullo` |
| Q8 布局 | 列路径 prefill（VNNI、`rows>1`）直接量化为 `[block][row]`，行扫 stride ~292 B |

### 宿主微基准（gate 22×18944，8 线程，暖机后）

| 配置 | ms |
| --- | --- |
| 改前（约） | ~4.0–4.4 |
| 改后 | **~3.5–3.7**（~15%） |

### 同包络（`PREFILL=0`，冷启动 1 stream×3）

| 配置 | TTFT median | decode | 文本 |
| --- | --- | --- | --- |
| 改前列路径（§16） | 907.2 | 5.47 | OK |
| **本轮列路径** | **838.8** | 5.50 | OK |
| ollama（历史） | ~150 | ~7.8 | — |

### 含义

1. 列路径仍是生产默认；本轮约 **−68 ms TTFT（−7.5%）**，文本正确。
2. 距 ollama ~150 ms 仍有约 5.6×；下一刀需更大杠杆（整图带宽/调度），而非再拧单核算术。
3. `*QuantizedLinear*` PASS。

## 18. 第十三轮：AVX `QuantizeQ8K` + Q8 激活复用

### 改动

| 项 | 说明 |
| --- | --- |
| `QuantizeQ8K` | AVX2+F16C：`cvtph_ps` / `cvtps_epi32` / pack；sums 用 `maddubs` |
| Q8 cache | `thread_local` 单槽，键为 `(input.data, rows, inner, blockMajor)`；q→k→v、gate→up 命中 |
| `INFERLOOP_CPU_Q8_CACHE=0` | 关复用（默认开） |

### 同包络（`PREFILL=0`，冷启动 1 stream×3）

| 配置 | TTFT median | decode | 文本 |
| --- | --- | --- | --- |
| §17 列路径 | 838.8 | 5.50 | OK |
| AVX quant + `Q8_CACHE=0` | 794.7 | 5.54 | OK |
| **AVX quant + cache（默认）** | **782.9** | 5.54 | OK |
| ollama（历史） | ~150 | ~7.8 | — |

### 含义

1. 相对 §17 **−56 ms（−6.7%）**；其中 AVX quant ≈ −44 ms，cache ≈ −12 ms。
2. 相对最初 ~860–907 列路径累计约 **−10–14%**；距 ollama 仍约 **5.2×**。
3. 下一刀需跨算子/整图级（带宽、融合、或加载期 remap 后再试 packed prefill）。

## 19. 第十四轮：CPU 单实例拓扑 + LLAMA backend 路线

### 19.1 已落地：CPU 拓扑对齐 llama.cpp `n_threads`

| 项 | 说明 |
| --- | --- |
| `DetectServingDeviceCount` | 默认把 `cpu_device_count>1` **钳制为 1**；需 `INFERLOOP_CPU_ALLOW_MULTI_INSTANCE=1` 才允许多副本 |
| `run.sh` | 7B 强制 `cpu_device_count=1`；导出 `INFERLOOP_CPU_OP_THREADS`（默认 8）；0.5B LB 默认允许 multi |
| `plugin.cpp` | 注释明确：并行在算子池，不在 N 份模型副本 |
| 并发 bench / 0.5B 资格 | 显式设置 `INFERLOOP_CPU_ALLOW_MULTI_INSTANCE=1` |

**为何**：`RegisterOneServicePerDevice` × N 会加载 N 份权重并各起 Reactor；再叠加 `INFERLOOP_CPU_OP_THREADS=8` 会过订阅。llama.cpp / ollama 是 **1 context × n_threads**。7B TTFT 路径必须是后者。

这不缩小 5× 内核差距，但避免错误拓扑掩盖后续对比。

### 19.2 战略：启用现有 LLAMA backend（报告推荐）

分析结论：`cpu-reference` 列点积 + 逐算子调用的 Amdahl 上限无法到 ~150 ms（Linear 归零仍 ~265 ms）。应保留 InferLoop HTTP/调度/准入/取消，把 CPU forward 切到仓库已有 LLAMA adapter。

| 阻塞 | 状态 |
| --- | --- |
| `find_package(llama)` / 完整 llama 包 | **P1 已解**：vcpkg feature `llama`（`llama-cpp` + `ggml[openmp]`）via `VCPKG_MANIFEST_FEATURES` |
| `INFERLOOP_ENGINE_ENABLE_GGUF` 仅允许 `ENGINE_CPU` | **P1 已解**：`linux-release-cpu-llama` 用 `GGUF=OFF`（llama 自载） |
| adapter `flash_attn` API 漂移 | **P1 已解**：`flash_attn_type` + `llama_memory_seq_rm` |
| provider bootstrap / tokenizer 契约 | **P1 部分**：token-id-only bootstrap 已 Init；HF tokenizer/ChatML 仍待 P1.5/P2 |
| edge `run.sh` provider YAML | **P1 已解**：`n_threads` / `n_gpu_layers:0` allowlist |
| 产品 FAQ「非 llama 包装」 | EE 路径需明确例外文案 |

**建议分期**

1. **P0（已做）**：单实例拓扑 + 对比口径说明。  
2. **P1（已做）**：preset 改名为 `linux-release-cpu-llama`、`find_package(llama)`、adapter API、最小 token-id-only bootstrap、edge YAML/镜像挂 libllama；本地 smoke：`Application startup successful` + serving registered。  
3. **P1.5（已做）**：抽出共享 `CQwen2TextCodec`（HF tokenizer + ChatML）；GGUF 旁有 `tokenizer.json` 时发 StructuredChat；`seqId→llama_seq_id` 映射；monitor 窗口加宽。OpenAI `/v1/chat/completions` 已返回 `"Hello!"`。  
4. **P2（诊断已落地 + 亲和性修复）**：见 §19.4。流式 TTFT 约 **320–350 ms**，decode 约 **127–133 ms/token**（宿主 smoke）。剩余：同 cpuset 与 ollama 正式 A/B；SynchronousBounded 仍建议迁出 Reactor。  
5. **并行（若坚持原生）**：Q4/Q6 tiled GEMM、非 Linear SIMD+MT、图级融合——独立于 LLAMA 切换的大工程。

### 19.3 对比口径修正（报告 §六）

后续正式证据需：相同 token IDs、cpuset（P-core）、镜像/二进制/模型 hash、decode 用引擎 `eval_count`、分加载/驻留/prefix-cache 三态测量。

### 19.4 P2：~165s「TTFT」根因与修复

**诊断矩阵（修复前，宿主 LLAMA，stream TTFT）**

| 阶段 | 耗时 |
| --- | --- |
| tokenizer Qualify | ~110–140 ms |
| `llama_model_load_from_file`（热盘） | ~2.4–2.7 s（冷盘曾 ~27 s） |
| context init | ~50–120 ms |
| 第 1/2 次 stream TTFT | **~115 s / ~115 s**（`both_slow`） |
| `llama_decode` prefill 14 tok | **~115 s** |
| `llama_decode` decode 1 tok | **~25 s** |

同机、同 `libllama`/`libggml*` 的裸 `llama_decode`：prefill ~350 ms、decode ~140 ms。  
`INFERLOOP_CPU_OP_THREADS=1` 时 InferLoop TTFT ≈ **1.8 s**（与裸 `n_threads=1` 一致）。

**根因（已证实）**：SDP `CThreadManager` 将 serving Reactor（`t21-1`）绑到**单核**（例如 `cpus=1`）。llama.cpp OpenMP 线程池在首次 graph 时从该线程继承 affinity，于是 `n_threads=8` 的全部 worker 也落在同一核上互相踩踏 → 比单线程还慢约 60×。  
`/proc/.../status` 可见 8 个 `t21-1` worker 的 `Cpus_allowed_list` 全为 `1`。

报告初判中正确的部分：非流式 wall ≠ TTFT；`/v1/models` ≠ ready；冷加载与 Qualify 是启动成本。  
**不正确的部分**：把 ~165s 主要归因为「冷加载混进首包」。在 serving 已注册后的驻留请求上，慢点就在被单核亲和性卡住的 `llama_decode`。

**修复**：`llm_llama_backend.cpp` 在 model load / threadpool warmup / `llama_decode` 期间用 `CScopedWidenCpuAffinity` 临时放宽到全部 online CPU，并在 Init 末做一次 1-token warmup 以便在宽 affinity 下创建 OpenMP 池；scope 结束恢复 Reactor 原 pin。

**修复后（宿主，`n_threads=8`，stream）**

| 项 | 结果 |
| --- | --- |
| model load（热） | ~2.4 s |
| threadpool warmup | ~115–125 ms |
| run1 / run2 stream TTFT | **343 ms / 322 ms** |
| prefill 14 tok | ~308–328 ms |
| decode 1 tok | ~127–133 ms |

相对历史 ollama 驻留 TTFT ~140 ms：decode 已同量级；短 prompt 的 TTFT 仍受 prefill 主导，正式 A/B 仍待同 cpuset 镜像对比。

### 19.5 Docker 同 envelope A/B（亲和性修复后）

证据目录：`temp/inferloop-edge-runtime/evidence/20260806-qwen25-7b-q4km-x86_64-docker/comparison-p2-affinity/`  
条件：各自容器 `--cpus=8 --memory=16g`，同一 `model.gguf`，stream 测量，`RUNS=3`（另有 1 次 warmup），`max_tokens=32`，`INFERLOOP_CPU_OP_THREADS=8` / ollama `num_thread=8`。镜像含亲和性修复 + `libllama`/`libggml*`。

| 指标（median） | InferLoop LLAMA | ollama 0.11.4 | InferLoop / ollama |
| --- | ---: | ---: | ---: |
| TTFT (ms) | **419.6** | **145.9** | **2.88×** |
| decode tok/s | **7.58** | **8.32** | **0.91×** |

- decode 已接近门槛（≥ 0.90×）。
- 早期 ollama Modelfile 缺 ChatML（`{{ .Prompt }}` → 14 tok），InferLoop 为 22 tok，模板不对齐。

### 19.6 TTFT 差距拆解与第一轮优化

**纠正**：decode **并不比** ollama 快；对齐后约 **0.98×**（8.00 vs 8.16 tok/s）。慢的是 TTFT/prefill。

**公平 ChatML 后**（两边均为 22 prompt tokens，`comparison-p2-ttft-opt`）：

| 指标 | InferLoop | ollama | 比值 |
| --- | ---: | ---: | ---: |
| TTFT median | 417 ms | 145 ms | 2.88× |
| `llama_decode` prefill 22 tok | ~410 ms | prompt_eval ~121 ms | ~3.4× |
| decode tok/s | 8.00 | 8.16 | 0.98× |

同机裸 `libllama` 微基准：22 tok prefill 亦约 **400 ms** → 差距主要在 **research llama.cpp / ggml-cpu 的 batched GEMM**，不是 HTTP/Agent 包装。ollama 0.11.4 使用多份 CPU 变体（`libggml-cpu-alderlake.so` 等）+ `--batch-size 512 --no-mmap`。

已落地配置对齐：
- `flash_attn: 1`（默认开启）
- `use_mmap: 0`（对齐 `--no-mmap`）
- `n_batch`/`n_ubatch` = 512
- 对比脚本 ollama Modelfile 改为 Qwen ChatML

**未消除的 ~3× prefill 差**：需下一轮重建/选型更接近 ollama 的 ggml-cpu（Alder Lake / AVX-VNNI 变体矩阵），或对标其 runner 的 prefill 路径。## 20. 第十五轮：ggml b9030 hybrid patch（decode 经典 vec_dot + prefill 8x8 repack）

> **2026-08-07**。目标：把 decode（M=1 GEMV）从 8x8 repack 的劣势路径切回经典
> `vec_dot`（对齐 ollama 解码速度），同时保住 prefill 的 8x8 repack GEMM 吞吐。

### 20.1 动机（上一轮遗留）

- b9030 的 8x8 repack **gemv 对 M=1 有回退**：llama-bench tg32 ≈ 9.13-9.33 tok/s，
  而 ollama（经典 vec_dot）≈ 9.97。
- 关闭 repack 后 decode 回到 9.66-9.88，但 **prefill pp22 从 59.2 掉到 44.7**（GEMM 也变慢）。
- 结论：不能整体开关，需要**按 nrows 分叉**——decode（nrows≤3）走 vec_dot，prefill（nrows>3）
  保留 repack GEMM/GEMV。

### 20.2 落地改动（`ggml/src/ggml-cpu/repack.cpp`，diff 见 `/tmp/hybrid_repack.patch`）

1. `repack` buffer 的 `get_alloc_size` 改为 `2 * ggml_nbytes(tensor)`；`set_tensor` 在 repacked
   数据之后 `memcpy` 一份**原始权重布局**（Q4_K 8x8 repack 后大小与原始相等，无重叠）。
2. `forward_mul_mat_one_chunk` 的尾行循环加 `if constexpr`（`block_q4_K` + `GGML_TYPE_Q8_K`）：
   - `nrows > 3`（prefill）：保持原 **8x8 repack gemv**（快）。
   - `nrows <= 3`（decode/小批）：逐输出列调 **`ggml_vec_dot_q4_K_q8_K`**——
     `vx` 取原始权重副本行、`vy` 直接复用 wdata 中已逐行 `from_float` 量化好的 q8_K 激活
     （与经典路径完全一致，无需现场再量化）。
3. 其余类型（Q6_K/Q5_K/…）行为不变。

### 20.3 正确性

- prefill（M=14）argmax=34907，与未打补丁 b9030 **一致**（logits 差 ≤ 3e-6，仅舍入）。
- decode1/decode2（M=1 / M=2）argmax=4532 与基线一致；值差 ~0.6% 属 vec_dot 与 repack gemv
  不同累加次序经 28 层网络累积的浮点舍入，非权重错误。
- 逐 chunk 调试对比（全部 32 个列 chunk）：vec_dot vs repack gemv 最大差 ≤ 1e-6（仅舍入），
  证明原始权重副本在所有区域都正确。

### 20.4 llama-bench（裸 libllama，8 线程，同机）

| 配置 | pp22 (tok/s) | tg32 (tok/s) |
| --- | ---: | ---: |
| b9030 未打补丁（8x8 repack 全开） | 60.09 | 9.33 |
| b9030 hybrid（本轮） | 58.6-59.5 | **9.80-9.84** |
| repack 全关（历史） | 44.7 | 9.66-9.88 |

decode 追平 ollama 水平；prefill 几乎无损（≈ 2%）。

### 20.5 Docker 同 envelope 公平对比（2026-08-07，CPUSET_CPUS=0-15）

条件：`--cpus=8 --memory=16g` + `--cpuset-cpus=0-15`，强制 CPU
（`CUDA_VISIBLE_DEVICES=`、`OLLAMA_NUM_GPU=0`、`num_gpu: 0`），同一份 Q4_K_M GGUF、
同一提示词逐轮加 `Run N:` nonce 破 KV 缓存，stream 测量 3 轮。

| 指标（median） | InferLoop（hybrid） | ollama 0.11.4 | 比值 |
| --- | ---: | ---: | ---: |
| TTFT (ms) | **395**（393.9/395.4/417.1） | 476（502.9/476.3/471.9） | **0.83×** |
| decode tok/s | **9.75**（9.75/9.69/9.89） | 9.87（9.87/9.86/9.89） | **≈1.00×** |

对比 08-06（InferLoop 9.36 vs ollama 9.97）：本回合 decode 基本持平
（9.75 vs 9.87 tok/s），TTFT 领先 ~17%。证据：
`evidence/20260807-qwen25-7b-q4km-x86_64-docker/comparison/`。

### 20.6 遗留热点（下一轮候选）

- **Q6_K 在 x86 无 repack traits**（`ggml_repack_get_optimal_repack_type` 的 Q6_K 分支只 gate
  在 `ggml_cpu_has_neon()`，x86 上永远返回 nullptr）→ 29 个 Q6_K 张量（ffn_down×14、attn_v×18、
  output）pp/tg 全走经典 vec_dot，占 pp22 约 **17.6%** 时间。可把 Q6_K 8x8 同样做 hybrid 或补
  AVX2 变体，预计 prefill 再提 ~10%。
- decode 侧 Q6_K 已与 ollama 同走经典 vec_dot，非本轮差距来源。

## 附：为什么是 Q4 模型，输出却是 fp16？

不矛盾。**Q4_K_M 是 weight-only（仅权重）量化**：模型权重以 4-bit/6-bit 压缩存储，
但**激活（输入）与输出张量始终是 fp16**，计算时在 fp32 内完成反量化+乘加后再舍入回
fp16。也就是说：

- “跑 Qwen 7B Q4” = 权重压缩（4.68 GB 的 GGUF，而不是 ~15 GB 的 fp16 权重）；
- “fp16 输出” = 引擎线性层接口的输入/输出 dtype 恒为 F16（`CTensorView.dtype=F16`），
  与权重用什么精度存无关；
- 复现程序比较的“fp16 输出”就是引擎真实写给下一层的中间张量——正是这里暴露了
  batch 输出全零的 bug（若只对比 fp32 累加器或只看最终文本，可能被采样掩盖）。


- `test_llm_gpu_serving_cpu_ops`：**21/21 PASS**（含线程池、Q4 batch、Q4_Kx8 decode/prefill）。
- `test_llm_gpu_serving_qwen2_cpu`（HF golden）：**PASS**。
- debug 自检：batch vs 逐行参考 maxDiff ≤ 0.015625（Q4_K）/ 逐位一致（Q6_K）。
- 并行/串行输出逐位一致（并行路径每输出元素恰好一个线程计算）。
- `build.sh` 资格：`result=PASS`（含 OOM guard、并发、SSE 资格）。
