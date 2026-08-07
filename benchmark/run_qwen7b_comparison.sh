#!/usr/bin/env bash
# Qwen2.5-7B-Instruct Q4_K_M comparison under one 8-vCPU/16-GiB envelope.
set -euo pipefail

BENCH_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MODEL_DIR="${MODEL_DIR:?set MODEL_DIR to the pinned qwen25-7b-q4km bundle}"
OUTPUT_DIR="${OUTPUT_DIR:-$PWD/qwen7b-comparison}"
INFERLOOP_IMAGE="${INFERLOOP_IMAGE:-inferloop-edge-runtime:0.1.2-qwen7b-q4km}"
OLLAMA_IMAGE="${OLLAMA_IMAGE:-ollama/ollama:0.11.4}"
RUN_OLLAMA="${RUN_OLLAMA:-1}"
MAX_TOKENS="${MAX_TOKENS:-32}"
RUNS="${RUNS:-3}"
PROMPT="${PROMPT:-Explain in one sentence why deterministic memory limits matter for edge AI.}"
CPUSET_CPUS="${CPUSET_CPUS:-}"
# Operator-level matmul threads for the single InferLoop instance. This is the
# llama.cpp-equivalent knob: ollama is measured with num_thread=8 below, so the
# same 8-thread envelope is applied to InferLoop's in-op column slicing.
INFERLOOP_CPU_OP_THREADS="${INFERLOOP_CPU_OP_THREADS:-8}"
INFERLOOP_CONTAINER=inferloop-qwen7b-benchmark
OLLAMA_CONTAINER=ollama-qwen7b-benchmark
OLLAMA_VOLUME=ollama-qwen7b-benchmark-data

# CPU-only comparison: hide host GPUs from both engines. CUDA_VISIBLE_DEVICES /
# NVIDIA_VISIBLE_DEVICES cover nvidia-container-toolkit runs; OLLAMA_NUM_GPU=0
# and OLLAMA_GPU_LAYERS=0 override ollama's default GPU autodetect.
DOCKER_CPU_ARGS=(--cpus=8 \
    -e CUDA_VISIBLE_DEVICES= \
    -e NVIDIA_VISIBLE_DEVICES=void \
    -e OLLAMA_NUM_GPU=0 \
    -e OLLAMA_GPU_LAYERS=0 \
    -e OMP_NUM_THREADS=8)
if [[ -n "$CPUSET_CPUS" ]]; then
    DOCKER_CPU_ARGS+=(--cpuset-cpus="$CPUSET_CPUS")
fi

mkdir -p "$OUTPUT_DIR"
MODEL_DIR="$(realpath "$MODEL_DIR")"
OUTPUT_DIR="$(realpath "$OUTPUT_DIR")"

cleanup()
{
    docker rm -f "$INFERLOOP_CONTAINER" "$OLLAMA_CONTAINER" >/dev/null 2>&1 || true
    docker volume rm "$OLLAMA_VOLUME" >/dev/null 2>&1 || true
}
trap cleanup EXIT
cleanup

wait_http()
{
    url="$1"
    attempts="$2"
    for ((attempt = 0; attempt < attempts; ++attempt)); do
        if curl -fsS --max-time 2 "$url" >/dev/null 2>&1; then
            return 0
        fi
        sleep 1
    done
    return 1
}

inferloop_started_ns="$(date +%s%N)"
docker run -d --name "$INFERLOOP_CONTAINER" \
    --memory=16g --memory-swap=16g "${DOCKER_CPU_ARGS[@]}" --pids-limit=512 \
    --read-only --tmpfs /tmp:size=256m \
    -e INFERLOOP_MODEL_PROFILE=qwen25-7b-q4km \
    -e INFERLOOP_CPU_DEVICE_COUNT=1 \
    -e INFERLOOP_CPU_OP_THREADS="$INFERLOOP_CPU_OP_THREADS" \
    -e OMP_NUM_THREADS="$INFERLOOP_CPU_OP_THREADS" \
    -e OPENBLAS_NUM_THREADS=1 \
    -p 18443:8443 "$INFERLOOP_IMAGE" serve >/dev/null
if ! wait_http http://127.0.0.1:18443/v1/models 900; then
    docker logs "$INFERLOOP_CONTAINER" > "$OUTPUT_DIR/inferloop.log" 2>&1 || true
    echo "InferLoop Qwen 7B service did not become ready" >&2
    exit 1
fi
# /v1/models can answer before the LLM serving reactor is registered. SDP
# markers land in the in-container run_log, not necessarily docker stdout.
serving_ready=0
for ((attempt = 0; attempt < 900; ++attempt)); do
    if docker exec "$INFERLOOP_CONTAINER" sh -c \
        'grep -R -q "LLM GPU serving service registered" /tmp/inferloop-edge-runtime/log 2>/dev/null'; then
        serving_ready=1
        break
    fi
    # Fallback: container may have crashed mid-init.
    if [[ "$(docker inspect -f '{{.State.Running}}' "$INFERLOOP_CONTAINER" 2>/dev/null || echo false)" != "true" ]]; then
        break
    fi
    sleep 1
done
if [[ "$serving_ready" -ne 1 ]]; then
    docker logs "$INFERLOOP_CONTAINER" > "$OUTPUT_DIR/inferloop.log" 2>&1 || true
    docker exec "$INFERLOOP_CONTAINER" sh -c \
        'find /tmp/inferloop-edge-runtime/log -type f -name "*.log" -exec cat {} \;' \
        > "$OUTPUT_DIR/inferloop-runtime.log" 2>/dev/null || true
    echo "InferLoop serving reactor did not register" >&2
    exit 1
fi
sleep 2
inferloop_ready_ns="$(date +%s%N)"
python3 "$BENCH_DIR/measure_qwen7b_stream.py" \
    --engine inferloop \
    --url http://127.0.0.1:18443/v1/chat/completions \
    --model qwen2.5-7b-instruct-q4_k_m \
    --output "$OUTPUT_DIR/inferloop.json" \
    --runs "$RUNS" --max-tokens "$MAX_TOKENS" --prompt "$PROMPT"
docker logs "$INFERLOOP_CONTAINER" > "$OUTPUT_DIR/inferloop.log" 2>&1
docker exec "$INFERLOOP_CONTAINER" sh -c \
    'find /tmp/inferloop-edge-runtime/log -type f -name "*.log" -exec cat {} \;' \
    > "$OUTPUT_DIR/inferloop-runtime.log"
docker exec "$INFERLOOP_CONTAINER" cat /tmp/inferloop-edge-runtime/conf/llm_common.yaml \
    > "$OUTPUT_DIR/inferloop-effective-llm-config.yaml"
docker inspect "$INFERLOOP_IMAGE" > "$OUTPUT_DIR/inferloop-image-inspect.json"
docker exec "$INFERLOOP_CONTAINER" sh -c \
    'echo memory.current=$(cat /sys/fs/cgroup/memory.current); echo memory.peak=$(cat /sys/fs/cgroup/memory.peak); cat /sys/fs/cgroup/memory.events' \
    > "$OUTPUT_DIR/inferloop-cgroup.txt"
printf 'startup_ms=%s\n' "$(( (inferloop_ready_ns - inferloop_started_ns) / 1000000 ))" \
    > "$OUTPUT_DIR/inferloop-startup.evidence"
docker rm -f "$INFERLOOP_CONTAINER" >/dev/null

if [[ "$RUN_OLLAMA" == "1" ]]; then
    docker image inspect "$OLLAMA_IMAGE" >/dev/null 2>&1 || docker pull "$OLLAMA_IMAGE"
    docker volume create "$OLLAMA_VOLUME" >/dev/null
    ollama_import_started_ns="$(date +%s%N)"
    docker run -d --name "$OLLAMA_CONTAINER" \
        --memory=16g --memory-swap=16g "${DOCKER_CPU_ARGS[@]}" --pids-limit=512 \
        -v "$MODEL_DIR:/models:ro" -v "$OLLAMA_VOLUME:/root/.ollama" \
        -p 11434:11434 "$OLLAMA_IMAGE" >/dev/null
    if ! wait_http http://127.0.0.1:11434/api/tags 300; then
        docker logs "$OLLAMA_CONTAINER" > "$OUTPUT_DIR/ollama.log" 2>&1 || true
        echo "Ollama service did not become ready" >&2
        exit 1
    fi
    docker exec -i "$OLLAMA_CONTAINER" sh -c 'cat > /tmp/Modelfile' <<'EOF'
FROM /models/model.gguf
TEMPLATE """{{ if .System }}<|im_start|>system
{{ .System }}<|im_end|>
{{ end }}{{ if .Prompt }}<|im_start|>user
{{ .Prompt }}<|im_end|>
{{ end }}<|im_start|>assistant
{{ .Response }}<|im_end|>
"""
PARAMETER num_ctx 2048
PARAMETER num_gpu 0
PARAMETER temperature 0
PARAMETER stop "<|im_start|>"
PARAMETER stop "<|im_end|>"
EOF
    docker exec "$OLLAMA_CONTAINER" ollama create qwen2.5-7b-q4km -f /tmp/Modelfile \
        > "$OUTPUT_DIR/ollama-create.log" 2>&1
    ollama_import_finished_ns="$(date +%s%N)"
    docker rm -f "$OLLAMA_CONTAINER" >/dev/null

    ollama_started_ns="$(date +%s%N)"
    docker run -d --name "$OLLAMA_CONTAINER" \
        --memory=16g --memory-swap=16g "${DOCKER_CPU_ARGS[@]}" --pids-limit=512 \
        -v "$OLLAMA_VOLUME:/root/.ollama" \
        -p 11434:11434 "$OLLAMA_IMAGE" >/dev/null
    if ! wait_http http://127.0.0.1:11434/api/tags 300; then
        docker logs "$OLLAMA_CONTAINER" > "$OUTPUT_DIR/ollama.log" 2>&1 || true
        echo "Ollama benchmark service did not become ready" >&2
        exit 1
    fi
    ollama_ready_ns="$(date +%s%N)"
    python3 "$BENCH_DIR/measure_qwen7b_stream.py" \
        --engine ollama \
        --url http://127.0.0.1:11434/api/chat \
        --model qwen2.5-7b-q4km \
        --output "$OUTPUT_DIR/ollama.json" \
        --runs "$RUNS" --max-tokens "$MAX_TOKENS" --prompt "$PROMPT"
    docker logs "$OLLAMA_CONTAINER" > "$OUTPUT_DIR/ollama.log" 2>&1
    docker inspect "$OLLAMA_IMAGE" > "$OUTPUT_DIR/ollama-image-inspect.json"
    docker exec "$OLLAMA_CONTAINER" sh -c \
        'echo memory.current=$(cat /sys/fs/cgroup/memory.current); echo memory.peak=$(cat /sys/fs/cgroup/memory.peak); cat /sys/fs/cgroup/memory.events' \
        > "$OUTPUT_DIR/ollama-cgroup.txt"
    {
        printf 'import_ms=%s\n' "$(( (ollama_import_finished_ns - ollama_import_started_ns) / 1000000 ))"
        printf 'server_ready_ms=%s\n' "$(( (ollama_ready_ns - ollama_started_ns) / 1000000 ))"
    } > "$OUTPUT_DIR/ollama-startup.evidence"
fi

(cd "$MODEL_DIR" && sha256sum model.gguf) > "$OUTPUT_DIR/model-sha256.evidence"
{
    uname -srm
    printf 'cpuset_cpus=%s\n' "${CPUSET_CPUS:-quota-only}"
} > "$OUTPUT_DIR/host.evidence"
lscpu > "$OUTPUT_DIR/lscpu.evidence"
echo "comparison evidence: $OUTPUT_DIR"
