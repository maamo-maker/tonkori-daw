#pragma once
#include <functional>
#include <juce_core/juce_core.h>

/*  The network of the stems as one graph (src/stems/StemNet.h) against demucs.cpp's own layers. In a file of its own: Eigen in the self-test's
    main file would take more memory to compile than there is. */
namespace stemnet { void tests (const juce::File& dir, bool all, const std::function<void (bool, const juce::String&)>& check, const std::function<void (const juce::String&)>& say); }
