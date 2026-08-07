#!/bin/sh
# InferLoop Edge Runtime container entrypoint.
#
#   run.sh serve            Standard profile (n_ctx=2048, daily experience)
#   run.sh serve-strict     Strict OOM profile (n_ctx=96, qualification)
#   run.sh test             Qualification tests (CPU GTest + HF golden)
#   run.sh oom-guard        Reverse OOM gate (must run under low cgroup limit)
#
# Profile can also be selected with INFERLOOP_PROFILE=standard|strict.
set -eu

ROOT=/opt/inferloop-edge-runtime
WORK_ROOT="${INFERLOOP_WORK_ROOT:-/tmp/inferloop-edge-runtime}"
MODEL="${INFERLOOP_QWEN2_MODEL_DIR:-${INFERLOOP_QWEN05B_MODEL:-$ROOT/models/qwen}}"
MODEL_PROFILE="${INFERLOOP_MODEL_PROFILE:-auto}"
MANIFEST="${INFERLOOP_QWEN2_MANIFEST:-$MODEL/qwen2-artifact-manifest.yaml}"

select_model_profile()
{
    if [ "$MODEL_PROFILE" = "auto" ]; then
        if [ -f "$MODEL/model.gguf" ]; then
            MODEL_PROFILE=qwen25-7b-q4km
        else
            MODEL_PROFILE=qwen25-05b-f16
        fi
    fi

    case "$MODEL_PROFILE" in
        qwen25-05b-f16)
            MODEL_FILE="${INFERLOOP_QWEN2_MODEL_FILE:-$MODEL/model.safetensors}"
            MODEL_LABEL=Qwen2.5-0.5B-Instruct-F16
            DEFAULT_CPU_DEVICE_COUNT=4
            MODEL_VOCAB_SIZE=151936
            NUM_LAYERS=24
            NUM_KV_HEADS=2
            HEAD_DIM=64
            KV_BYTES_PER_TOKEN=12288
            ;;
        qwen25-7b-q4km)
            MODEL_FILE="${INFERLOOP_QWEN2_MODEL_FILE:-$MODEL/model.gguf}"
            MODEL_LABEL=Qwen2.5-7B-Instruct-Q4_K_M
            DEFAULT_CPU_DEVICE_COUNT=1
            MODEL_VOCAB_SIZE=152064
            NUM_LAYERS=28
            NUM_KV_HEADS=4
            HEAD_DIM=128
            KV_BYTES_PER_TOKEN=57344
            ;;
        *)
            echo "unsupported INFERLOOP_MODEL_PROFILE: $MODEL_PROFILE" >&2
            exit 2
            ;;
    esac
}

select_model_profile

banner()
{
    cat <<'BANNER'
=====================================================================
  InferLoop Edge Runtime (CPU Experience Edition)
  Deterministic edge inference · closed-source · non-commercial use
  https://inferloop.dev · fangw717161@gmail.com
=====================================================================
BANNER
}

run_tests()
{
    banner
    if [ -x "$ROOT/test_llm_gpu_serving_cpu_ops" ]; then
        echo "InferLoop Edge Runtime: operator GTest"
        "$ROOT/test_llm_gpu_serving_cpu_ops"
    else
        echo "InferLoop Edge Runtime: operator GTest skipped (LLAMA preset)"
    fi

    if [ "$MODEL_PROFILE" = "qwen25-05b-f16" ]; then
        if [ -x "$ROOT/test_llm_gpu_serving_qwen2_cpu" ]; then
            echo "InferLoop Edge Runtime: Qwen2.5-0.5B HF golden/integration GTest"
            INFERLOOP_QWEN05B_MODEL="$MODEL" \
                "$ROOT/test_llm_gpu_serving_qwen2_cpu"
        else
            echo "InferLoop Edge Runtime: Qwen2 HF golden skipped (LLAMA preset)"
        fi
    else
        echo "InferLoop Edge Runtime: $MODEL_LABEL uses the HTTP qualification profile"
    fi

    echo "InferLoop Edge Runtime: Agent load-balancing unit GTest"
    "$ROOT/test_inferloop_agent_services"

    echo "InferLoop Edge Runtime: PASS"
}

run_oom_guard()
{
    banner
    echo "Reverse OOM gate: expected 'CPU cold-load memory admission rejected'"
    echo "and a non-zero exit that is NEVER 137."
    set +e
    INFERLOOP_QWEN05B_MODEL="$MODEL" \
        "$ROOT/test_llm_gpu_serving_qwen2_cpu"
    status=$?
    set -e
    if [ "$status" -eq 137 ]; then
        echo "FAIL: kernel OOM kill detected" >&2
        exit 1
    fi
    echo "controlled status=$status"
}

render_edge_config()
{
    PROFILE="${INFERLOOP_PROFILE:-standard}"
    if [ "$PROFILE" = "strict" ]; then
        CTX=96
        BATCH=96
        UBATCH=96
        KV_SAFETY_MB=64
        # Strict memory qualification stays deterministic with a single
        # instance; multi-instance is a standard-profile feature.
        CPU_DEVICE_COUNT=1
    else
        CTX=2048
        # Align with ollama runner --batch-size 512 for CPU prefill.
        BATCH=512
        UBATCH=512
        KV_SAFETY_MB=64
        # Number of concurrent inference instances to start. Each instance
        # holds one complete model (0.5B FP16 ~1.2 GiB, 7B Q4 ~4.4 GiB).
        # Default TTFT path uses 1 instance + INFERLOOP_CPU_OP_THREADS
        # (llama.cpp-style op pool). Multi-copy LB needs
        # INFERLOOP_CPU_ALLOW_MULTI_INSTANCE=1 or the plugin clamps to 1.
        #   0.5B FP16: INFERLOOP_CPU_DEVICE_COUNT=4 (12 GiB qualification)
        #   7B Q4:    INFERLOOP_CPU_DEVICE_COUNT=1 -> ~4.5 GiB
        CPU_DEVICE_COUNT="${INFERLOOP_CPU_DEVICE_COUNT:-$DEFAULT_CPU_DEVICE_COUNT}"
        if [ "$MODEL_PROFILE" = "qwen25-7b-q4km" ] &&
           [ "${INFERLOOP_CPU_ALLOW_MULTI_INSTANCE:-0}" != "1" ] &&
           [ "$CPU_DEVICE_COUNT" -gt 1 ]; then
            echo "forcing cpu_device_count=1 for 7B Q4 (op-thread MT); set INFERLOOP_CPU_ALLOW_MULTI_INSTANCE=1 to override"
            CPU_DEVICE_COUNT=1
        fi
    fi
    # Op-pool / llama.cpp thread count (default 8). For LLAMA this maps to
    # n_threads / n_threads_batch; for ENGINE_CPU it was the op pool size.
    CPU_OP_THREADS="${INFERLOOP_CPU_OP_THREADS:-8}"
    export INFERLOOP_CPU_OP_THREADS="$CPU_OP_THREADS"
    # 0.5B qualification historically starts 4 model copies for Agent LB demos.
    # Keep that opt-in at the plugin gate; 7B TTFT stays single-instance.
    if [ "$MODEL_PROFILE" = "qwen25-05b-f16" ]; then
        export INFERLOOP_CPU_ALLOW_MULTI_INSTANCE="${INFERLOOP_CPU_ALLOW_MULTI_INSTANCE:-1}"
    fi
    echo "InferLoop Edge Runtime profile: $PROFILE (n_ctx=$CTX n_batch=$BATCH, instances=$CPU_DEVICE_COUNT, threads=$CPU_OP_THREADS)"

    if [ -z "${INFERLOOP_QWEN2_MANIFEST:-}" ]; then
        MANIFEST="$MODEL/qwen2-artifact-manifest.yaml"
    fi
    # LLAMA P1: GGUF weights + tokenizer sidecar files for later OpenAI text.
    # Manifest is optional for the token-id-only Init path.
    if [ ! -f "$MODEL_FILE" ]; then
        echo "serve requires $MODEL_LABEL weights at $MODEL_FILE" >&2
        exit 2
    fi
    if [ "$MODEL_PROFILE" = "qwen25-05b-f16" ]; then
        if [ ! -f "$MODEL/config.json" ] ||
           [ ! -f "$MODEL/generation_config.json" ] ||
           [ ! -f "$MODEL/tokenizer.json" ] ||
           [ ! -f "$MODEL/tokenizer_config.json" ] ||
           [ ! -f "$MANIFEST" ]; then
            echo "serve requires a complete $MODEL_LABEL bundle under $MODEL" >&2
            exit 2
        fi
    fi

    mkdir -p "$WORK_ROOT"
    rm -rf "$WORK_ROOT/conf" "$WORK_ROOT/log" "$WORK_ROOT/bin" \
           "$WORK_ROOT/lib" "$WORK_ROOT/plugin"
    mkdir -p "$WORK_ROOT/conf" "$WORK_ROOT/log" "$WORK_ROOT/bin" "$WORK_ROOT/lib" "$WORK_ROOT/plugin"
    cp "$ROOT/conf/inferloop_edge.yaml" "$WORK_ROOT/conf/inferloop_edge.yaml"
    ln -s "$ROOT/bin/inferloop_edge" "$WORK_ROOT/bin/inferloop_edge"
    ln -s "$ROOT/lib/libsdp.so" "$WORK_ROOT/lib/libsdp.so"
    # Stage optional llama.cpp shared objects when the LLAMA preset baked them.
    for so in "$ROOT"/lib/libllama.so* "$ROOT"/lib/libggml*.so*; do
        [ -e "$so" ] || continue
        ln -s "$so" "$WORK_ROOT/lib/$(basename "$so")"
    done
    for plugin in "$ROOT"/plugin/*.so; do
        ln -s "$plugin" "$WORK_ROOT/plugin/$(basename "$plugin")"
    done

    cat > "$WORK_ROOT/conf/llm_common.yaml" <<EOF
llm_agent_admission:
  server_queue_high_watermark: 0
  req_cache_capacity: 8
  req_cache_resume_threshold: 4
  cancel_terminal_grace_sec: 120
  cancel_route_capacity: 8

llm_gpu_serving_service:
  model_path: "$MODEL_FILE"
  model_architecture: "qwen2"
  # Concurrent inference instances (one model copy each). Prefer 1 for
  # CPU TTFT: parallelism = llama.cpp n_threads, not N weight replicas.
  cpu_device_count: $CPU_DEVICE_COUNT
  n_ctx: $CTX
  n_batch: $BATCH
  n_ubatch: $UBATCH
  max_sequences: 1
  max_queue_slots: 1
  max_accepted_ingress_bytes: 268435456
  max_prepared_host_bytes: 268435456
  max_serving_host_bytes: 536870912
  media_file_root: ""
  device_step_watchdog_timeout_sec: 300
  device_step_watchdog_check_sec: 1
  capacity_snapshot_heartbeat_sec: 1
  capacity_snapshot_queue_low_watermark_pct: 50
  capacity_snapshot_queue_high_watermark_pct: 80
  max_media_metadata_bytes: 16384
  max_media_known_bytes: 8388608
  native:
    kv_bytes_per_token: $KV_BYTES_PER_TOKEN
    kv_safety_margin_mb: $KV_SAFETY_MB
    provider:
      n_threads: $CPU_OP_THREADS
      n_threads_batch: $CPU_OP_THREADS
      n_gpu_layers: 0
      flash_attn: 1
      offload_kqv: 0
      use_mmap: 0
EOF
}

cmd="${1:-}"
if [ -z "$cmd" ]; then
    cmd="${INFERLOOP_MODE:-serve}"
fi
case "$cmd" in
    test)
        run_tests
        ;;
    oom-guard)
        run_oom_guard
        ;;
    serve)
        banner
        render_edge_config
        export WORK_ROOT
        export WORK_DATA_ROOT="$WORK_ROOT"
        cd "$WORK_ROOT"
        exec "$ROOT/bin/inferloop_edge" -n 1 -H "$WORK_ROOT"
        ;;
    serve-strict)
        banner
        INFERLOOP_PROFILE=strict render_edge_config
        export WORK_ROOT
        export WORK_DATA_ROOT="$WORK_ROOT"
        cd "$WORK_ROOT"
        exec "$ROOT/bin/inferloop_edge" -n 1 -H "$WORK_ROOT"
        ;;
    *)
        echo "usage: $0 [serve|serve-strict|test|oom-guard]" >&2
        exit 2
        ;;
esac
