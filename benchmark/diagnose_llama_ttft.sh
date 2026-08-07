#!/usr/bin/env bash
# P2 minimum diagnostic matrix for LLAMA CPU TTFT.
#
# Waits for serving registration (not just /v1/models), then runs TWO streamed
# chat completions and reports 1st vs 2nd TTFT (first SSE content event).
#
# Usage:
#   diagnose_llama_ttft.sh --root <edge-root> [--port 8443] [--work /tmp/...]
set -euo pipefail

ROOT=""
PORT=8443
WORK=""
PROMPT="Say hi in one word."
MAX_TOKENS=8
MODEL="qwen2.5-7b"
CPU_OP_THREADS="${INFERLOOP_CPU_OP_THREADS:-8}"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --root) ROOT="$2"; shift 2 ;;
        --port) PORT="$2"; shift 2 ;;
        --work) WORK="$2"; shift 2 ;;
        --prompt) PROMPT="$2"; shift 2 ;;
        --max-tokens) MAX_TOKENS="$2"; shift 2 ;;
        --model) MODEL="$2"; shift 2 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

if [[ -z "$ROOT" || ! -x "$ROOT/bin/inferloop_edge" ]]; then
    echo "ERROR: --root must point at a staged edge runtime (bin/inferloop_edge)" >&2
    exit 2
fi
WORK="${WORK:-/tmp/inferloop-llama-ttft-diag-$$}"
OUT="$WORK/out"
mkdir -p "$OUT"
export INFERLOOP_WORK_ROOT="$WORK/work"
export INFERLOOP_MODEL_PROFILE="${INFERLOOP_MODEL_PROFILE:-qwen25-7b-q4km}"
export INFERLOOP_CPU_OP_THREADS="$CPU_OP_THREADS"
export LD_LIBRARY_PATH="$ROOT/lib:$ROOT/plugin${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

# Local run.sh with ROOT rewritten.
sed "s|^ROOT=/opt/inferloop-edge-runtime|ROOT=$ROOT|" "$ROOT/run.sh" > "$WORK/run_local.sh"
chmod +x "$WORK/run_local.sh"

proc_start_ns="$(date +%s%N)"
"$WORK/run_local.sh" serve > "$OUT/serve.log" 2>&1 &
SERVER_PID=$!
cleanup() {
    kill "$SERVER_PID" 2>/dev/null || true
    wait "$SERVER_PID" 2>/dev/null || true
}
trap cleanup EXIT

wait_log() {
    local pattern="$1"
    local timeout_s="$2"
    local i
    for i in $(seq 1 "$timeout_s"); do
        if [[ -d "$INFERLOOP_WORK_ROOT/log" ]] && \
           rg -q "$pattern" "$INFERLOOP_WORK_ROOT"/log/*/run_log/*.log 2>/dev/null; then
            echo "$i"
            return 0
        fi
        if ! kill -0 "$SERVER_PID" 2>/dev/null; then
            echo "server exited while waiting for: $pattern" >&2
            return 1
        fi
        sleep 1
    done
    echo "timeout waiting for: $pattern" >&2
    return 1
}

echo "[diag] waiting for serving registration..."
reg_s="$(wait_log 'LLM GPU serving service registered' 600)"
serving_ready_ns="$(date +%s%N)"
echo "[diag] serving registered after ${reg_s}s from process start"

# Extra settle so Agent has the downstream handle (report §2 race).
sleep 2

BASE="http://127.0.0.1:${PORT}"
# Prefer listening port from conf if run.sh rewrote work root on same host.
if ! curl -sS -m 2 "$BASE/v1/models" >/dev/null 2>&1; then
    # Edge may bind only after plugins load; wait briefly.
    for i in $(seq 1 60); do
        curl -sS -m 2 "$BASE/v1/models" >/dev/null 2>&1 && break
        sleep 1
    done
fi

measure_once() {
    local label="$1"
    local out_json="$2"
    python3 - "$BASE/v1/chat/completions" "$MODEL" "$PROMPT" "$MAX_TOKENS" "$out_json" <<'PY'
import json, sys, time, urllib.request
url, model, prompt, max_tokens, out_path = sys.argv[1:6]
max_tokens = int(max_tokens)
body = {
    "model": model,
    "messages": [{"role": "user", "content": prompt}],
    "max_tokens": max_tokens,
    "temperature": 0,
    "stream": True,
}
started = time.perf_counter_ns()
req = urllib.request.Request(
    url, data=json.dumps(body).encode(),
    headers={"Content-Type": "application/json"}, method="POST")
content_times = []
content = []
with urllib.request.urlopen(req, timeout=900) as resp:
    for raw in resp:
        line = raw.decode().strip()
        if not line.startswith("data: ") or line == "data: [DONE]":
            continue
        event = json.loads(line[6:])
        delta = event["choices"][0].get("delta", {})
        if "content" in delta:
            content_times.append(time.perf_counter_ns())
            content.append(delta["content"])
finished = time.perf_counter_ns()
if not content_times:
    raise SystemExit("no content tokens in stream")
result = {
    "ttft_ms": (content_times[0] - started) / 1e6,
    "wall_ms": (finished - started) / 1e6,
    "completion_tokens": len(content_times),
    "response": "".join(content),
}
open(out_path, "w").write(json.dumps(result, indent=2) + "\n")
print(json.dumps(result))
PY
}

echo "[diag] request #1 (cold/resident boundary)..."
req1_ns="$(date +%s%N)"
measure_once first "$OUT/run1.json" | tee "$OUT/run1.stdout"
echo "[diag] request #2 (resident)..."
req2_ns="$(date +%s%N)"
measure_once second "$OUT/run2.json" | tee "$OUT/run2.stdout"

# Extract cold-path timings from run_log
RUN_LOG="$(ls "$INFERLOOP_WORK_ROOT"/log/*/run_log/*.log | head -1)"
{
    echo "proc_start_to_serving_registered_ms=$(( (serving_ready_ns - proc_start_ns) / 1000000 ))"
    echo "req1_start_epoch_ns=$req1_ns"
    echo "req2_start_epoch_ns=$req2_ns"
    echo "--- run_log cold-path markers ---"
    rg -n 'tokenizer Qualify|model load done|context init done|init: model=|decode: kind=|serving service registered|dispatch requestId' \
        "$RUN_LOG" || true
} | tee "$OUT/timeline.txt"

python3 - "$OUT/run1.json" "$OUT/run2.json" <<'PY'
import json, sys
r1 = json.load(open(sys.argv[1]))
r2 = json.load(open(sys.argv[2]))
print("--- verdict ---")
print(f"run1_ttft_ms={r1['ttft_ms']:.1f} wall_ms={r1['wall_ms']:.1f} resp={r1['response']!r}")
print(f"run2_ttft_ms={r2['ttft_ms']:.1f} wall_ms={r2['wall_ms']:.1f} resp={r2['response']!r}")
if r1["ttft_ms"] > 5000 and r2["ttft_ms"] < 1000:
    print("conclusion=cold_load_or_warmup (1st slow, 2nd fast)")
elif r1["ttft_ms"] > 5000 and r2["ttft_ms"] > 5000:
    print("conclusion=both_slow (threads/backend/pagefault/repack/config)")
elif r1["ttft_ms"] < 1000 and r2["ttft_ms"] < 1000:
    print("conclusion=resident_ok (both stream TTFTs in expected band)")
else:
    print("conclusion=inspect_timeline")
PY

echo "[diag] artifacts under $OUT"
cp -f "$RUN_LOG" "$OUT/run_log.log"
cp -f "$OUT/serve.log" "$OUT/serve.log.bak" 2>/dev/null || true
tail -5 "$OUT/serve.log" > "$OUT/serve.tail.txt" || true
