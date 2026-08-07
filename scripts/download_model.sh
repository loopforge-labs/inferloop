#!/bin/sh
# Optional helper: fetch the frozen Qwen2.5-0.5B-Instruct model bundle into
# models/qwen/ so the image can be built with a digest-constrained model layer
# (or so `serve` can be run with a mounted model directory).
#
# Usage:
#   HF_ENDPOINT=https://huggingface.co ./scripts/download_model.sh
#
# The model is NOT redistributed by InferLoop; it stays under its original
# license. Keep the manifest SHA-256 identities unchanged.
set -eu

DIR="$(cd "$(dirname "$0")/.." && pwd)/models/qwen"
mkdir -p "$DIR"
BASE="${HF_ENDPOINT:-https://huggingface.co}/Qwen/Qwen2.5-0.5B-Instruct/resolve/main"

fetch()
{
    echo "downloading $1 ..."
    curl -fL --retry 3 -o "$DIR/$1" "$BASE/$1"
}

fetch model.safetensors
fetch config.json
fetch generation_config.json
fetch tokenizer.json
fetch tokenizer_config.json

verify()
{
    actual="$(sha256sum "$DIR/$1" | awk '{print $1}')"
    if [ "$actual" != "$2" ]; then
        echo "SHA-256 mismatch for $1: expected $2, got $actual" >&2
        exit 1
    fi
}

verify model.safetensors fdf756fa7fcbe7404d5c60e26bff1a0c8b8aa1f72ced49e7dd0210fe288fb7fe
verify config.json a562b0fc9f524355468704d09652ac6c9be1d9d0406785e8a97984bf8e2e97d9
verify generation_config.json 4696ffd04eb27179a2bfee3760972700a7b22244d8a18fec6172fe509d0a72a9
verify tokenizer.json c0382117ea329cdf097041132f6d735924b697924d6f6fc3945713e96ce87539
verify tokenizer_config.json 5b5d4f65d0acd3b2d56a35b56d374a36cbc1c8fa5cf3b3febbbfabf22f359583

echo "model bundle staged at $DIR"
echo "SHA-256 verification passed; run scripts/build.sh"
