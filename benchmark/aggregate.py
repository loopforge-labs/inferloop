#!/usr/bin/env python3
"""Aggregate per-engine benchmark result.json files into a comparison table.

Usage:
    aggregate.py result_inferloop.json [result_llama.json ...] [-o comparison_summary.md]
"""
import argparse
import json
import sys
from pathlib import Path


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("results", nargs="+", help="result.json files")
    ap.add_argument("-o", "--output", default="comparison_summary.md")
    args = ap.parse_args()

    rows = []
    for path in args.results:
        data = json.loads(Path(path).read_text())
        rows.append(data)

    lines = [
        "# 引擎严格对比汇总",
        "",
        "| 引擎 | 启动 | 正向 OOM | 反向 OOM | TTFT (ms) | tokens/s | 退出码 |",
        "| --- | --- | --- | --- | --- | --- | --- |",
    ]
    for r in rows:
        lines.append(
            "| {engine} | {startup} | {oom} | {reverse_oom} | {ttft_ms} | {tps} | {exit_code} |".format(
                engine=r.get("engine", "?"),
                startup=r.get("startup", "?"),
                oom=r.get("oom_events", "?"),
                reverse_oom=r.get("reverse_oom", "?"),
                ttft_ms=r.get("ttft_ms", "N/A"),
                tps=r.get("tokens_per_sec", "N/A"),
                exit_code=r.get("exit_code", "?"),
            )
        )
    lines.append("")
    lines.append("> 数据来源：`aggregate.py`。`NOT-EXECUTED` 表示该引擎未在本制品内执行，不填推测值。")
    Path(args.output).write_text("\n".join(lines) + "\n")
    print(f"wrote {args.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
