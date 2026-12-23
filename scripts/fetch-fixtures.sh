#!/usr/bin/env bash
# The files the robots read from the source tree, without the rest of libs/: whisper.cpp's samples/jfk.wav (public
# domain; the MIDI robot's speech) and LibAAF's test/aaf (the File menu robot's AAF imports, and the chaos robot's).
# For the robots job, which runs the app the self-tests job built and has no libs/ of its own. Each at the commit in
# deps.lock, fetched shallow and sparse (only those paths' files come down). A tree scripts/fetch-deps.sh already
# made at that commit is left as it is.
set -euo pipefail
cd "$(dirname "$0")/.."

# sparse_at NAME DIR PATTERN...: DIR holds only PATTERN's files of deps.lock's NAME at its commit
sparse_at () {
    local name="$1" dir="$2"; shift 2
    local url rev
    url=$(awk -v n="$name" '$1==n{print $2}' deps.lock)
    rev=$(awk -v n="$name" '$1==n{print $3}' deps.lock)
    if [ -d "$dir/.git" ] && [ "$(git -C "$dir" rev-parse HEAD 2>/dev/null)" = "$rev" ]; then
        echo "$dir already at $rev"; return
    fi
    rm -rf "$dir"
    git init -q "$dir"
    git -C "$dir" remote add origin "$url"
    git -C "$dir" config core.sparseCheckout true
    printf '%s\n' "$@" > "$dir/.git/info/sparse-checkout"
    git -C "$dir" fetch -q --depth 1 --filter=blob:none origin "$rev"
    git -C "$dir" checkout -q FETCH_HEAD
    echo "$dir at $rev: $(find "$dir" -type f -not -path "$dir/.git/*" | wc -l | tr -d ' ') files ($*)"
}

mkdir -p libs
sparse_at whisper_cpp libs/whisper.cpp /samples/jfk.wav
sparse_at libaaf libs/libaaf /test/aaf/
test -s libs/whisper.cpp/samples/jfk.wav
ls libs/libaaf/test/aaf/*.aaf > /dev/null
