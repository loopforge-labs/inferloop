# Benchmark harness — 严格对比

本目录提供与 **llama.cpp / vLLM / TRT-LLM** 的严格对比执行器。方法论见
`docs/comparison_methodology.md`。

| 引擎 | 脚本 | 前提 |
| --- | --- | --- |
| llama.cpp | `run_llama_cpp.sh` | llama-server + 同源 checkpoint 的 GGUF |
| vLLM | `run_vllm.sh` | CUDA 目标机 + vLLM |
| TRT-LLM | `run_trtllm.sh` | TensorRT-LLM 目标机 |

每个脚本：

1. 以固定条件启动服务（模型、prompt、内存上限、CPU、禁 swap）；
2. 记录启动就绪、TTFT、inter-token 时延、tokens/s、`memory.peak`/`memory.events`；
3. 反向预算（768 MiB）验证受控拒绝 vs OOM 137；
4. 输出 `result.json` 与 `metrics.txt`。

汇总：

```bash
python3 aggregate.py result.json [更多引擎的 result.json]
```

> 原则：只记录可复现实测数据。未执行的引擎标记 `NOT-EXECUTED`，不填推测值。
