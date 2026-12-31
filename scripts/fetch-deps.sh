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

# Ableton Link (GPL-2.0-or-later) and the standalone Asio it uses (Boost Software License 1.0), headers only:
# Transport > Ableton Link. Asio is pinned to the commit Link's own submodule names.
clone_at "$(awk '$1=="link"{print $2}' deps.lock)" "$(awk '$1=="link"{print $3}' deps.lock)" libs/link
clone_at "$(awk '$1=="asio"{print $2}' deps.lock)" "$(awk '$1=="asio"{print $3}' deps.lock)" libs/link/modules/asio-standalone

# libmysofa (BSD-3-Clause): reading SOFA (AES69) HRTF files for the binaural monitor (Tonkori Immersive, phase 5).
clone_at "$(awk '$1=="libmysofa"{print $2}' deps.lock)" "$(awk '$1=="libmysofa"{print $3}' deps.lock)" libs/libmysofa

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

# Stem separation: demucs.cpp (MIT, Sevag H), Demucs v4 inference in C++, and Eigen (MPL-2.0), the maths it runs on.
clone_at "$(awk '$1=="demucs_cpp"{print $2}' deps.lock)" "$(awk '$1=="demucs_cpp"{print $3}' deps.lock)" libs/demucs.cpp
# Its fixes (patches/demucs): reset to the pinned tree, then apply them in order.
git -C libs/demucs.cpp checkout -q -- .
git -C libs/demucs.cpp clean -fq
for p in patches/demucs/*.patch; do
    [ -e "$p" ] || continue
    echo "applying $p"
    git -C libs/demucs.cpp apply --whitespace=nowarn "$PWD/$p"
done
# Speech-to-Text: whisper.cpp (MIT, the ggml authors) v1.9.6, with its ggml (MIT); its samples/jfk.wav (public domain) is the self-test's speech.
clone_at "$(awk '$1=="whisper_cpp"{print $2}' deps.lock)" "$(awk '$1=="whisper_cpp"{print $3}' deps.lock)" libs/whisper.cpp
EIGEN_URL=$(awk '$1=="eigen"{print $2}' deps.lock)
EIGEN_SHA=$(awk '$1=="eigen"{print $3}' deps.lock | sed 's/^sha256://')
if [ ! -f libs/eigen/.tonkori-$EIGEN_SHA ]; then
    rm -rf libs/eigen libs/eigen.tar.gz
    curl -fsSL --retry 3 -o libs/eigen.tar.gz "$EIGEN_URL"
    echo "$EIGEN_SHA  libs/eigen.tar.gz" | shasum -a 256 -c -
    mkdir -p libs/eigen
    tar xzf libs/eigen.tar.gz -C libs/eigen --strip-components 1
    rm libs/eigen.tar.gz
    touch libs/eigen/.tonkori-$EIGEN_SHA
fi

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
