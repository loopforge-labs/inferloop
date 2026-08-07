#!/usr/bin/env bash
# Qwen2.5-7B-Instruct Q4_K_M concurrent comparison under one CPU/memory envelope.
set -euo pipefail

BENCH_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MODEL_DIR="${MODEL_DIR:?set MODEL_DIR to the pinned qwen25-7b-q4km bundle}"
OUTPUT_DIR="${OUTPUT_DIR:-$PWD/qwen7b-concurrent-comparison}"
INFERLOOP_IMAGE="${INFERLOOP_IMAGE:-inferloop-edge-runtime:0.1.2-qwen7b-q4km}"
OLLAMA_IMAGE="${OLLAMA_IMAGE:-ollama/ollama:0.11.4}"
CPUSET_CPUS="${CPUSET_CPUS:-}"
CONCURRENCY="${CONCURRENCY:-8}"
BATCHES="${BATCHES:-3}"
WARMUP="${WARMUP:-1}"
MAX_TOKENS="${MAX_TOKENS:-32}"
PROMPT="${PROMPT:-Explain in one sentence why deterministic memory limits matter for edge AI.}"
INFERLOOP_CONTAINER=inferloop-qwen7b-concurrent
OLLAMA_CONTAINER=ollama-qwen7b-concurrent
OLLAMA_VOLUME=ollama-qwen7b-concurrent-data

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
    docker container rm --force "$INFERLOOP_CONTAINER" "$OLLAMA_CONTAINER" \
        >/dev/null 2>&1 || true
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

wait_inferloop_instances()
{
    attempts="$1"
    for ((attempt = 0; attempt < attempts; ++attempt)); do
        registered="$(docker exec "$INFERLOOP_CONTAINER" sh -c \
            'grep -rh "LLM GPU serving service registered" /tmp/inferloop-edge-runtime/log 2>/dev/null || true' \
            | sed -n 's/.*id=\([0-9][0-9]*\),.*/\1/p' | sort -u | wc -l)"
        if [[ "$registered" -ge "$CONCURRENCY" ]]; then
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
    -e INFERLOOP_CPU_DEVICE_COUNT="$CONCURRENCY" \
    -e INFERLOOP_CPU_ALLOW_MULTI_INSTANCE=1 \
    -p 18443:8443 "$INFERLOOP_IMAGE" serve >/dev/null
if ! wait_http http://127.0.0.1:18443/v1/models 900 ||
   ! wait_inferloop_instances 900; then
    docker logs "$INFERLOOP_CONTAINER" > "$OUTPUT_DIR/inferloop.log" 2>&1 || true
    echo "InferLoop $CONCURRENCY-service profile did not become ready" >&2
    exit 1
fi
inferloop_ready_ns="$(date +%s%N)"
python3 "$BENCH_DIR/measure_qwen7b_concurrent.py" \
    --engine inferloop \
    --url http://127.0.0.1:18443/v1/chat/completions \
    --model qwen2.5-7b-instruct-q4_k_m \
    --output "$OUTPUT_DIR/inferloop.json" \
    --concurrency "$CONCURRENCY" --batches "$BATCHES" --warmup "$WARMUP" \
    --max-tokens "$MAX_TOKENS" --prompt "$PROMPT"
docker logs "$INFERLOOP_CONTAINER" > "$OUTPUT_DIR/inferloop.log" 2>&1
docker exec "$INFERLOOP_CONTAINER" sh -c \
    'find /tmp/inferloop-edge-runtime/log -type f -name "*.log" -exec cat {} \;' \
    > "$OUTPUT_DIR/inferloop-runtime.log"
docker exec "$INFERLOOP_CONTAINER" cat /tmp/inferloop-edge-runtime/conf/llm_common.yaml \
    > "$OUTPUT_DIR/inferloop-effective-llm-config.yaml"
docker exec "$INFERLOOP_CONTAINER" sh -c \
    'echo memory.current=$(cat /sys/fs/cgroup/memory.current); echo memory.peak=$(cat /sys/fs/cgroup/memory.peak); cat /sys/fs/cgroup/memory.events' \
    > "$OUTPUT_DIR/inferloop-cgroup.txt"
docker exec "$INFERLOOP_CONTAINER" sh -c \
    'for task in /proc/1/task/*; do printf "tid=%s comm=" "${task##*/}"; cat "$task/comm"; grep "^Cpus_allowed_list:" "$task/status"; done' \
    > "$OUTPUT_DIR/inferloop-thread-affinity.txt"
printf 'startup_ms=%s\ninstances=%s\n' \
    "$(( (inferloop_ready_ns - inferloop_started_ns) / 1000000 ))" "$CONCURRENCY" \
    > "$OUTPUT_DIR/inferloop-startup.evidence"
docker container rm --force "$INFERLOOP_CONTAINER" >/dev/null

docker image inspect "$OLLAMA_IMAGE" >/dev/null 2>&1 || docker pull "$OLLAMA_IMAGE"
docker volume create "$OLLAMA_VOLUME" >/dev/null
docker run -d --name "$OLLAMA_CONTAINER" \
    --memory=16g --memory-swap=16g "${DOCKER_CPU_ARGS[@]}" --pids-limit=512 \
    -e OLLAMA_NUM_PARALLEL="$CONCURRENCY" \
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
docker container rm --force "$OLLAMA_CONTAINER" >/dev/null

ollama_started_ns="$(date +%s%N)"
docker run -d --name "$OLLAMA_CONTAINER" \
    --memory=16g --memory-swap=16g "${DOCKER_CPU_ARGS[@]}" --pids-limit=512 \
    -e OLLAMA_NUM_PARALLEL="$CONCURRENCY" \
    -v "$OLLAMA_VOLUME:/root/.ollama" \
    -p 11434:11434 "$OLLAMA_IMAGE" >/dev/null
if ! wait_http http://127.0.0.1:11434/api/tags 300; then
    docker logs "$OLLAMA_CONTAINER" > "$OUTPUT_DIR/ollama.log" 2>&1 || true
    echo "Ollama benchmark service did not become ready" >&2
    exit 1
fi
ollama_ready_ns="$(date +%s%N)"
python3 "$BENCH_DIR/measure_qwen7b_concurrent.py" \
    --engine ollama \
    --url http://127.0.0.1:11434/api/chat \
    --model qwen2.5-7b-q4km \
    --output "$OUTPUT_DIR/ollama.json" \
    --concurrency "$CONCURRENCY" --batches "$BATCHES" --warmup "$WARMUP" \
    --max-tokens "$MAX_TOKENS" --prompt "$PROMPT"
docker logs "$OLLAMA_CONTAINER" > "$OUTPUT_DIR/ollama.log" 2>&1
docker exec "$OLLAMA_CONTAINER" sh -c \
    'echo memory.current=$(cat /sys/fs/cgroup/memory.current); echo memory.peak=$(cat /sys/fs/cgroup/memory.peak); cat /sys/fs/cgroup/memory.events' \
    > "$OUTPUT_DIR/ollama-cgroup.txt"
printf 'server_ready_ms=%s\nparallel=%s\n' \
    "$(( (ollama_ready_ns - ollama_started_ns) / 1000000 ))" "$CONCURRENCY" \
    > "$OUTPUT_DIR/ollama-startup.evidence"

docker inspect "$INFERLOOP_IMAGE" > "$OUTPUT_DIR/inferloop-image-inspect.json"
docker inspect "$OLLAMA_IMAGE" > "$OUTPUT_DIR/ollama-image-inspect.json"
(cd "$MODEL_DIR" && sha256sum model.gguf) > "$OUTPUT_DIR/model-sha256.evidence"
{
    uname -srm
    printf 'cpuset_cpus=%s\n' "${CPUSET_CPUS:-quota-only}"
} > "$OUTPUT_DIR/host.evidence"
lscpu > "$OUTPUT_DIR/lscpu.evidence"
echo "concurrent comparison evidence: $OUTPUT_DIR"
