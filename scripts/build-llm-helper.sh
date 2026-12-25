#!/usr/bin/env bash
# Builds Tonkori LLM, the Assistant's helper program (src/llm/helper), from llama.cpp at the commit pinned in deps.lock,
# into llm-helper/. CI and local builds use it; you never need to run it by hand. Built once per pin: the stamp holds
# the commit, this script and the helper's own two files.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
URL=$(awk '$1=="llama_cpp"{print $2}' "$ROOT/deps.lock")
REV=$(awk '$1=="llama_cpp"{print $3}' "$ROOT/deps.lock")
OUT="$ROOT/llm-helper"
WORK="$OUT/work"
sum () { cat "$@" | (shasum -a 256 2>/dev/null || sha256sum) | cut -c1-16; }
STAMP="$REV $(sum "$0" "$ROOT/src/llm/helper/main.cpp" "$ROOT/src/llm/helper/CMakeLists.txt")"

if [ -f "$OUT/.stamp" ] && [ "$(cat "$OUT/.stamp")" = "$STAMP" ] && [ -x "$OUT/Tonkori LLM" ]; then
    echo "Tonkori LLM ($REV) already built"; exit 0
fi

mkdir -p "$WORK"
if [ ! -d "$WORK/llama.cpp/.git" ] || [ "$(git -C "$WORK/llama.cpp" rev-parse HEAD 2>/dev/null)" != "$REV" ]; then
    rm -rf "$WORK/llama.cpp"
    git init -q "$WORK/llama.cpp"
    git -C "$WORK/llama.cpp" remote add origin "$URL"
    git -C "$WORK/llama.cpp" fetch -q --depth 1 origin "$REV"
    git -C "$WORK/llama.cpp" checkout -q FETCH_HEAD
fi

ARGS=(-S "$ROOT/src/llm/helper" -B "$WORK/build" -DLLAMA_DIR="$WORK/llama.cpp" -DCMAKE_BUILD_TYPE=Release)
command -v ccache >/dev/null && ARGS+=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
command -v ninja >/dev/null && ARGS+=(-G Ninja)
[ "$(uname -s)" = Darwin ] && ARGS+=(-DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0)
cmake "${ARGS[@]}" > "$OUT/configure.txt" 2>&1 || { tail -40 "$OUT/configure.txt"; exit 1; }
cmake --build "$WORK/build" --target tonkori_llm -j "$( (sysctl -n hw.ncpu 2>/dev/null || nproc) )"

rm -f "$OUT/Tonkori LLM"
cp "$WORK/build/out/Tonkori LLM" "$OUT/Tonkori LLM"
strip -S "$OUT/Tonkori LLM" 2>/dev/null || true             # the debug information only
# the licences that travel with it
mkdir -p "$OUT/licences"
cp "$WORK/llama.cpp/LICENSE" "$OUT/licences/llama.cpp - MIT.txt"
for f in "$WORK/llama.cpp/licenses/"*; do [ -f "$f" ] && cp "$f" "$OUT/licences/"; done
echo "$STAMP" > "$OUT/.stamp"
ls -la "$OUT"
