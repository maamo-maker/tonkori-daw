#!/bin/bash
# Mistakes the Linux build accepts and the Mac's (ARM) compiler refuses. Run before a push: exit 1 if any is found.
#
# juce::jmax / jmin / jlimit with size_t (unsigned long on the Mac) pull in JUCE's SIMD register wherever
# juce_dsp is included, and NEON has none for unsigned long: use std::max / std::min for size_t.
cd "$(dirname "$0")/.." || exit 2
found=$(grep -rnE "j(max|min|limit) ?<(size_t|std::size_t|unsigned long|juce::uint64|uint64)>" src tests \
          --include=*.h --include=*.cpp --include=*.inc | grep -v "^src/vendor/")
if [ -n "$found" ]; then
  echo "Mac-only compile errors (use std::max / std::min / std::clamp for size_t):"
  echo "$found"
  exit 1
fi
# A job behind a progress window derives from tonkori::ProgressWindow (src/ui/ProgressJob.h): JUCE's own setProgress,
# called from the job's thread, races with the window's progress bar on the message thread.
found=$(grep -rnE "public +juce::ThreadWithProgressWindow" src --include=*.h --include=*.cpp --include=*.inc \
          | grep -v "^src/ui/ProgressJob.h:" | grep -v "^src/vendor/")
if [ -n "$found" ]; then
  echo "Progress-window jobs must derive from tonkori::ProgressWindow (its setProgress is safe from the job's thread):"
  echo "$found"
  exit 1
fi
echo "check-mac-traps: none found"
