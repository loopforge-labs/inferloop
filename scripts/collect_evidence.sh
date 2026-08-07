#!/bin/sh
# Collect qualification evidence (gtest + cgroup memory) into $1.
set -eu

ROOT=/opt/inferloop-edge-runtime
OUTPUT="${1:-/tmp/inferloop-edge-runtime-evidence}"
WORK_ROOT="${INFERLOOP_WORK_ROOT:-/tmp/inferloop-edge-runtime}"
MODEL="${INFERLOOP_QWEN05B_MODEL:-/opt/inferloop-edge-runtime/models/qwen}"
mkdir -p "$OUTPUT"

sha256sum "$ROOT"/bin/inferloop_edge "$ROOT"/lib/libsdp.so \
    "$ROOT"/plugin/*.so "$ROOT"/test_llm_gpu_serving_* > "$OUTPUT/SHA256SUMS"
cat /proc/self/cgroup > "$OUTPUT/cgroup.txt"
cat /sys/fs/cgroup/memory.max > "$OUTPUT/memory.max"
cat /sys/fs/cgroup/memory.current > "$OUTPUT/memory.current.before"
cat /sys/fs/cgroup/memory.peak > "$OUTPUT/memory.peak.before"
cat /sys/fs/cgroup/memory.events > "$OUTPUT/memory.events.before"

set +e
"$ROOT/test_llm_gpu_serving_cpu_ops" \
    --gtest_output="xml:$OUTPUT/cpu_ops.xml" > "$OUTPUT/cpu_ops.log" 2>&1
cpu_ops_rc=$?
INFERLOOP_QWEN05B_MODEL="$MODEL" \
    "$ROOT/test_llm_gpu_serving_qwen2_cpu" \
    --gtest_output="xml:$OUTPUT/qwen2_cpu.xml" > "$OUTPUT/qwen2_cpu.log" 2>&1
qwen2_rc=$?
"$ROOT/test_inferloop_agent_services" \
    --gtest_output="xml:$OUTPUT/agent_services.xml" > "$OUTPUT/agent_services.log" 2>&1
agent_rc=$?
set -e

cat /sys/fs/cgroup/memory.current > "$OUTPUT/memory.current.after"
cat /sys/fs/cgroup/memory.peak > "$OUTPUT/memory.peak.after"
cat /sys/fs/cgroup/memory.events > "$OUTPUT/memory.events.after"
printf 'model=%s\ncpu_ops_rc=%s\nqwen2_rc=%s\n' \
    "$MODEL" "$cpu_ops_rc" "$qwen2_rc" > "$OUTPUT/model.txt"
printf 'agent_rc=%s\n' "$agent_rc" >> "$OUTPUT/model.txt"

if [ "$cpu_ops_rc" -ne 0 ] || [ "$qwen2_rc" -ne 0 ] || [ "$agent_rc" -ne 0 ]; then
    printf 'result=FAIL\n' > "$OUTPUT/result.txt"
    echo "collect_evidence FAIL: cpu_ops_rc=$cpu_ops_rc qwen2_rc=$qwen2_rc agent_rc=$agent_rc" >&2
    exit 1
fi
printf 'result=PASS\n' > "$OUTPUT/result.txt"
