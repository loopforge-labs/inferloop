#!/bin/sh
# Download the pinned Qwen2.5-7B-Instruct Q4_K_M release profile.
set -eu

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIR="${1:-$ROOT/models/qwen}"
HF_ENDPOINT="${HF_ENDPOINT:-https://hf-mirror.com}"
HF_REVISION=a09a35458c702b33eeacc393d103063234e8bc28
GGUF_URL="${GGUF_URL:-https://www.modelscope.cn/models/Qwen/Qwen2.5-7B-Instruct-GGUF/resolve/master/qwen2.5-7b-instruct-q4_k_m.gguf}"

mkdir -p "$DIR"

fetch()
{
    url="$1"
    output="$2"
    expected="$3"
    if [ -f "$DIR/$output" ] &&
       [ "$(sha256sum "$DIR/$output" | awk '{print $1}')" = "$expected" ]; then
        echo "verified $output"
        return
    fi
    echo "downloading $output ..."
    curl -fL --retry 5 --retry-delay 2 -C - -o "$DIR/$output" "$url"
}

verify()
{
    actual="$(sha256sum "$DIR/$1" | awk '{print $1}')"
    if [ "$actual" != "$2" ]; then
        echo "SHA-256 mismatch for $1: expected $2, got $actual" >&2
        exit 1
    fi
}

BASE="$HF_ENDPOINT/Qwen/Qwen2.5-7B-Instruct/resolve/$HF_REVISION"
fetch "$BASE/config.json" config.json 7463bb0ea78315365e6c6b74de4e73bbcc8359dfb0c5a737584e077d42c0b03c
fetch "$BASE/generation_config.json" generation_config.json 3a8f9087e486054c8a4a08dae2e5a3ba62e23da212b5b8c08bc42cb983c3459f
fetch "$BASE/tokenizer.json" tokenizer.json c0382117ea329cdf097041132f6d735924b697924d6f6fc3945713e96ce87539
fetch "$BASE/tokenizer_config.json" tokenizer_config.json 5b5d4f65d0acd3b2d56a35b56d374a36cbc1c8fa5cf3b3febbbfabf22f359583
fetch "$GGUF_URL" model.gguf 7376371b5fb12633c2d9fd4805c8312538072a59c1929db40c7d95794becab76

verify config.json 7463bb0ea78315365e6c6b74de4e73bbcc8359dfb0c5a737584e077d42c0b03c
verify generation_config.json 3a8f9087e486054c8a4a08dae2e5a3ba62e23da212b5b8c08bc42cb983c3459f
verify tokenizer.json c0382117ea329cdf097041132f6d735924b697924d6f6fc3945713e96ce87539
verify tokenizer_config.json 5b5d4f65d0acd3b2d56a35b56d374a36cbc1c8fa5cf3b3febbbfabf22f359583
verify model.gguf 7376371b5fb12633c2d9fd4805c8312538072a59c1929db40c7d95794becab76

cat > "$DIR/qwen2-artifact-manifest.yaml" <<EOF
schema: inferloop.qwen2.artifact-manifest.v1
provider_abi: inferloop.qwen2.dense-paged.gguf-q4k-q6k.v1
tokenizer_abi: huggingface.tokenizer-json.byte-level-bpe.v1
model_config:
  path: config.json
  sha256: 7463bb0ea78315365e6c6b74de4e73bbcc8359dfb0c5a737584e077d42c0b03c
generation_config:
  path: generation_config.json
  sha256: 3a8f9087e486054c8a4a08dae2e5a3ba62e23da212b5b8c08bc42cb983c3459f
weights:
  - path: model.gguf
    sha256: 7376371b5fb12633c2d9fd4805c8312538072a59c1929db40c7d95794becab76
tokenizer:
  - path: tokenizer.json
    sha256: c0382117ea329cdf097041132f6d735924b697924d6f6fc3945713e96ce87539
  - path: tokenizer_config.json
    sha256: 5b5d4f65d0acd3b2d56a35b56d374a36cbc1c8fa5cf3b3febbbfabf22f359583
EOF

echo "Qwen2.5-7B-Instruct Q4_K_M bundle staged at $DIR"
