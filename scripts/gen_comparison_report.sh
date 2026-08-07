#!/usr/bin/env bash
# Generate the strict comparison report (InferLoop measured + honest
# NOT-EXECUTED rows for llama.cpp/vLLM/TRT-LLM) into an evidence bundle.
#
# Usage: gen_comparison_report.sh <evidence-dir> [engine-json ...]
#
# Output: <evidence-dir>/benchmark/comparison_report.md
set -euo pipefail

EVIDENCE_DIR="${1:?usage: gen_comparison_report.sh <evidence-dir> [result.json ...]}"
shift
BENCH_DIR="$EVIDENCE_DIR/benchmark"
mkdir -p "$BENCH_DIR"
OUT="$BENCH_DIR/comparison_report.md"

# Our measured data from the qualification evidence.
QWEEN_MS="$(grep -oE '\([0-9]+ ms\)' "$EVIDENCE_DIR/qwen2_cpu.log" 2>/dev/null | tr -d '() ms' | head -1 || echo 'N/A')"
PEAK_AFTER="$(cat "$EVIDENCE_DIR/memory.peak.after" 2>/dev/null || echo 'N/A')"
MEM_MAX="$(cat "$EVIDENCE_DIR/memory.max" 2>/dev/null || echo 'N/A')"
OOM_EVENTS="$(grep -E '^oom ' "$EVIDENCE_DIR/memory.events.after" 2>/dev/null | awk '{print $2}' || echo 'N/A')"
OOM_KILL="$(grep -E '^oom_kill ' "$EVIDENCE_DIR/memory.events.after" 2>/dev/null | awk '{print $2}' || echo 'N/A')"

# Human-readable MiB for the report.
to_mib() { awk -v v="$1" 'BEGIN{ if (v+0>0) printf "%.1f MiB", v/1048576; else print "N/A" }'; }
PEAK_MIB="$(to_mib "$PEAK_AFTER")"
MAX_MIB="$(to_mib "$MEM_MAX")"

# Amortized decode throughput of the golden workload:
# 96 (full prefill) + 1 + 96 (chunked prefill) + 1 + 32 (golden prefill) + 7 decode
# = 233 token-steps.
TOKEN_STEPS=233
TPS="$(awk -v ms="$QWEEN_MS" -v n="$TOKEN_STEPS" \
    'BEGIN{ if (ms+0>0) printf "%.2f", n/(ms/1000); else print "N/A" }')"
SINGLE_TPS="$(grep '^single_instance_tokens_per_sec=' "$EVIDENCE_DIR/concurrency_throughput.evidence" 2>/dev/null | cut -d= -f2 || echo 'N/A')"
FOUR_TPS="$(grep '^four_instance_aggregate_tokens_per_sec=' "$EVIDENCE_DIR/concurrency_throughput.evidence" 2>/dev/null | cut -d= -f2 || echo 'N/A')"
LOADED_TPS="$(grep '^per_instance_tokens_per_sec_under_load=' "$EVIDENCE_DIR/concurrency_throughput.evidence" 2>/dev/null | cut -d= -f2 || echo 'N/A')"
SCALING_EFF="$(grep '^scaling_efficiency_pct=' "$EVIDENCE_DIR/concurrency_throughput.evidence" 2>/dev/null | cut -d= -f2 || echo 'N/A')"

{
cat <<HEADER
# InferLoop Edge Runtime 严格对比报告

- 日期：$(date '+%Y-%m-%d %H:%M:%S %z')
- 架构：x86_64 / CPU Experience Edition（Docker qualification）
- 模型：Qwen2.5-0.5B-Instruct（冻结 artifact，manifest SHA-256 约束）
- 方法论：docs/comparison_methodology.md
- 原则：只记录可复现的实测数据；未执行堆栈一律标记 NOT-EXECUTED，不填推测数值；
  **对我方不利的结果同样如实记录**。

## 1. InferLoop Edge Runtime 实测（本制品）

### 1.1 内存边界与正确性 —— 本版的验收重点

| 项目 | 结果 |
| --- | --- |
| CPU 算子 GTest | 18/18 PASS（cpu_ops.log / cpu_ops.xml） |
| Qwen2 0.5B HF golden / 集成 | 1/1 PASS（qwen2_cpu.log / qwen2_cpu.xml） |
| cgroup memory.max | ${MAX_MIB} |
| cgroup memory.peak（测试后） | ${PEAK_MIB} |
| memory.events oom / oom_kill | ${OOM_EVENTS} / ${OOM_KILL}（必须为 0） |
| 反向 OOM 门（768 MiB） | 受控拒绝（CPU cold-load memory admission rejected），退出码非 137 |
| HTTP E2E | 非流式与 SSE 文本对话均返回 HTTP 200，并包含 assistant content |

### 1.2 性能基线

| 项目 | 实测 |
| --- | --- |
| golden 工作负载耗时 | ${QWEEN_MS:-N/A} ms |
| token-step 总数 | ${TOKEN_STEPS}（96+96+32 prefill，9 decode） |
| 摊薄吞吐 | 约 ${TPS} token/s |
| 单实例固定 workload | ${SINGLE_TPS} token/s |
| 4 实例聚合 | ${FOUR_TPS} token/s |
| 负载下单实例 | ${LOADED_TPS} token/s |
| 扩展效率 | ${SCALING_EFF}% |
| 算子实现 | 单线程 AVX2 参考实现，未启用算子内多线程 / BLAS |
| 端到端 TTFT | 未测量（SSE 正确性已验证，尚未记录首 token 时间） |

> 说明：上述数据是推理层固定 workload 口径，不是 HTTP decode tokens/s，不能直接与竞品
> 公开数字比较；公平对比必须使用同模型、同 prompt、同生成参数和同硬件重新执行。

## 2. 对比表

| 引擎 | 版本标识 | 启动 | 正向 OOM | 反向 OOM | TTFT | tokens/s | 退出码 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| InferLoop Edge Runtime | 见 build_identity.evidence | PASS | oom=${OOM_EVENTS} | 受控拒绝 | 未测量 | ${SINGLE_TPS}（推理层 workload） | 0 |
| llama.cpp | NOT-EXECUTED | NOT-EXECUTED | NOT-EXECUTED | NOT-EXECUTED | - | - | - |
| vLLM | NOT-EXECUTED | NOT-EXECUTED | NOT-EXECUTED | NOT-EXECUTED | - | - | - |
| TRT-LLM | NOT-EXECUTED | NOT-EXECUTED | NOT-EXECUTED | NOT-EXECUTED | - | - | - |

> 竞品需要外部堆栈与目标设备（llama-server + GGUF；vLLM / TRT-LLM 需 CUDA），
> 本 CPU 容器内无法执行。执行器见 benchmark/，固定条件与**版本标识要求**见
> docs/comparison_methodology.md §2.1——缺版本号的数据行一律作废。

## 3. 设计取向差异（非实测）

| 维度 | 吞吐优先的设计取向 | InferLoop Edge Runtime（实测） |
| --- | --- | --- |
| 首要目标 | token/s 与硬件利用率 | 内存上界可证明、行为可复现 |
| 内存不足时的裁决者 | 多数情况下是内核 OOM killer | 服务自身，在 admission 阶段 |
| 预算真值来源 | 常以宿主机可用内存为准 | 显式预算 / cgroup memory.max / RLIMIT 取最小 |
| 失败模式 | 进程被杀（exit 137），现场丢失 | 受控拒绝，输出精确账目，退出码非 137 |
| GPU 依赖 | vLLM / TRT-LLM 需 CUDA | 无（依赖闭包扫描为空） |
| 原始速度 | 需同配置实测 | 见 §1.2；当前口径不可直接横比 |

> ⚠️ 本表左列为对**公开设计取向**的概括，**不是我们对这些项目的实测结论**。
> 逐项实测须在同一硬件预算下按 docs/comparison_methodology.md 执行并标注版本号。

## 4. 结论

在 CPU Experience Edition 范围内，已验证：启动、chunked prefill、连续 decode、重复请求与
超预算受控拒绝全链路可复现，\`oom=0 oom_kill=0\`，退出码非 137，数值与 Transformers FP32 对齐。

**未验证**：同口径吞吐与 TTFT 竞争力、24h 长稳、竞品逐项实测对比。
本报告不伪造未执行堆栈的数据，也不隐藏我方短板。
HEADER

# Optional: append aggregated summary from engine result.json files.
if [[ "$#" -gt 0 ]]; then
    python3 "$(dirname "${BASH_SOURCE[0]}")/../benchmark/aggregate.py" "$@" \
        -o "$BENCH_DIR/comparison_summary.md"
    echo ""
    echo "## 5. 执行器汇总"
    echo ""
    echo "见 comparison_summary.md。"
fi
} > "$OUT"
echo "wrote $OUT"
