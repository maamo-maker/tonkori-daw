#!/bin/bash
# Every patch applied, in order, to a clean copy of the tree it is for, as the build Mac does it (scripts/fetch-deps.sh).
# Run before a push that adds or changes a patch: a patch that fits only the copy it was made in stops the build at once.
set -u
cd "$(dirname "$0")/.."
root="$PWD"; bad=0
try() {     # try <the dependency's tree> <the folder of its patches>
    [ -e "$root/$1/.git" ] || { echo "check-patches: $1 is not here, skipped"; return; }
    local tmp; tmp="$(mktemp -d)"; rmdir "$tmp"
    git -C "$root/$1" worktree add -q --detach "$tmp" HEAD
    for p in "$root/$2"/*.patch; do
        [ -e "$p" ] || continue
        git -C "$tmp" apply --whitespace=nowarn "$p" || { echo "check-patches: $(basename "$p") does not apply"; bad=1; break; }
    done
    git -C "$root/$1" worktree remove --force "$tmp"
}
try libs/libaaf patches/libaaf
try libs/demucs.cpp patches/demucs
try libs/tracktion_engine/modules/juce patches/juce
try libs/tracktion_engine patches
[ $bad = 0 ] && echo "check-patches: all apply"
exit $bad
