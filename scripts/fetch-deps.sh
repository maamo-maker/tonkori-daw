#!/usr/bin/env bash
# Clones the pinned engine + JUCE into libs/. Used by CI; you never need to run this by hand.
set -euo pipefail
cd "$(dirname "$0")/.."

TE_URL=$(awk '$1=="tracktion_engine"{print $2}' deps.lock)
TE_REV=$(awk '$1=="tracktion_engine"{print $3}' deps.lock)
JUCE_URL=$(awk '$1=="juce"{print $2}' deps.lock)
JUCE_REV=$(awk '$1=="juce"{print $3}' deps.lock)

mkdir -p libs

clone_at () {
    local url="$1" rev="$2" dir="$3"
    if [ -d "$dir/.git" ] && [ "$(git -C "$dir" rev-parse HEAD)" = "$rev" ]; then
        echo "$dir already at $rev"; return
    fi
    rm -rf "$dir"
    git init -q "$dir"
    git -C "$dir" remote add origin "$url"
    git -C "$dir" fetch -q --depth 1 origin "$rev"
    git -C "$dir" checkout -q FETCH_HEAD
}

clone_at "$TE_URL"   "$TE_REV"   libs/tracktion_engine
clone_at "$JUCE_URL" "$JUCE_REV" libs/tracktion_engine/modules/juce

# Rubber Band (time-stretching, R3 engine), built from its single-file source.
RB_URL=$(awk '$1=="rubberband"{print $2}' deps.lock)
RB_REV=$(awk '$1=="rubberband"{print $3}' deps.lock)
clone_at "$RB_URL" "$RB_REV" libs/rubberband

# LibAAF (GPL-2.0-or-later): reading AAF files (Pro Tools, Media Composer, Premiere, Resolve).
clone_at "$(awk '$1=="libaaf"{print $2}' deps.lock)" "$(awk '$1=="libaaf"{print $3}' deps.lock)" libs/libaaf
# LibAAF fixes (patches/libaaf): reset to the pinned tree (and remove files a patch added on an
# earlier run), then apply them in order.
git -C libs/libaaf checkout -q -- .
git -C libs/libaaf clean -fq
for p in patches/libaaf/*.patch; do
    [ -e "$p" ] || continue
    echo "applying $p"
    git -C libs/libaaf apply --whitespace=nowarn "$PWD/$p"
done

# ARA SDK (Celemony, Apache 2.0): hosting Melodyne and other ARA editors.
for n in ARA_API ARA_Library; do
    clone_at "$(awk -v n=$n '$1==n{print $2}' deps.lock)" "$(awk -v n=$n '$1==n{print $3}' deps.lock)" "libs/ara_sdk/$n"
done

# JUCE fixes (patches/juce): reset to the pinned tree, then apply them in order. (Before the engine's reset
# below, which leaves the JUCE checkout inside it alone.)
git -C libs/tracktion_engine/modules/juce checkout -q -- .
for p in patches/juce/*.patch; do
    [ -e "$p" ] || continue
    echo "applying $p"
    git -C libs/tracktion_engine/modules/juce apply --whitespace=nowarn "$PWD/$p"
done

# Tonkori engine patches: reset to the pinned tree, then apply every patch in order. 'clean -f'
# (files, not folders: the JUCE checkout inside stays) removes files a patch added on an earlier
# run, which a cached tree still has.
git -C libs/tracktion_engine checkout -q -- .
git -C libs/tracktion_engine clean -fq
for p in patches/*.patch; do
    [ -e "$p" ] || continue
    echo "applying $p"
    git -C libs/tracktion_engine apply --whitespace=nowarn "$PWD/$p"
done
echo "deps ready"
