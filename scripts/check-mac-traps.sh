#!/bin/bash
# Mistakes the Linux build accepts and the Mac's (ARM) compiler refuses. Run before a push: exit 1 if any is found.
#
# juce::jmax / jmin / jlimit with size_t (unsigned long on the Mac) pull in JUCE's SIMD register wherever
# juce_dsp is included, and NEON has none for unsigned long: use std::max / std::min for size_t.
#
# An Apple framework's header after one of ours: ours bring in JUCE and "using namespace juce", and then Apple's Point,
# Rect or Component is ambiguous. Apple's headers go first in the file.
cd "$(dirname "$0")/.." || exit 2
found=$(grep -rnE "j(max|min|limit) ?<(size_t|std::size_t|unsigned long|juce::uint64|uint64)>" src tests \
          --include=*.h --include=*.cpp --include=*.inc | grep -v "^src/vendor/")
if [ -n "$found" ]; then
  echo "Mac-only compile errors (use std::max / std::min / std::clamp for size_t):"
  echo "$found"
  exit 1
fi
late=$(find src tests \( -name '*.cpp' -o -name '*.h' -o -name '*.mm' -o -name '*.inc' \) -not -path 'src/vendor/*' -print0 | xargs -0 awk '
  FNR == 1 { ours = 0 }
  /^[ \t]*#[ \t]*include[ \t]+("|<JuceHeader)/ { ours = 1 }
  ours && /^[ \t]*#[ \t]*(include|import)[ \t]+<(CoreFoundation|CoreServices|IOKit|DiskArbitration|ApplicationServices|Carbon|Cocoa|AppKit|Foundation|CoreAudio|CoreMIDI|AudioToolbox|AudioUnit|Security|SystemConfiguration)\// { print FILENAME ":" FNR ": " $0 }')
if [ -n "$late" ]; then
  echo "Mac-only compile errors (Apple's headers go before ours):"
  echo "$late"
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
# 24-bit pixels written into a picture by hand: a Mac gives 32 bits where juce::Image::RGB is asked for, and every pixel so
# written is see-through (the Spectral Editor's window, empty on a Mac until 30 December). Image::ARGB and PixelARGB, or setPixelAt.
found=$(grep -rnE "PixelRGB *\*|PixelRGB *>|pixelStride *== *3|\* *3 *\+ *[012] *\]" src --include=*.h --include=*.cpp --include=*.inc | grep -v "^src/vendor/" | grep -iE "PixelRGB|pixelStride" | grep -vE ":[0-9]+: *//")
if [ -n "$found" ]; then
  echo "24-bit pixels written by hand are see-through on a Mac (use juce::Image::ARGB with PixelARGB):"
  echo "$found"
  exit 1
fi
echo "check-mac-traps: none found"
