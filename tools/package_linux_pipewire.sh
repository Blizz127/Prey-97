#!/bin/sh
# [reconstructed] Package a local Linux SDL3/PipeWire build without copying ignored sounds.
set -eu
build_dir=${1:-build/linux-gcc16}
out=${2:-builds/Prey97-linux-x64-v6-pipewire.tar.gz}
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/Prey97/tools"
cp "$build_dir/prey_gpu98" "$stage/Prey97/"
cp -a game "$stage/Prey97/"
cp tools/sounds.json tools/generate_sounds.py "$stage/Prey97/tools/"
tar -czf "$out" -C "$stage" Prey97
printf '%s\n' "$out"
