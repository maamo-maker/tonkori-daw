#pragma once

#include <cstddef>
#include <memory>
#include <vector>

/*  The two small networks Convert to MIDI listens with, made for Tonkori (tools/midi-training: what they learnt from, and
    how). Plain C++ on Eigen, no JUCE, so that it is compiled optimised once and linked wherever it is used. The weights
    are part of the program (resources/midi-nets); nothing is fetched and nothing leaves the Mac.

    Both take a stretch of frames and answer for every frame of it. A stretch's first and last frames know nothing of what
    lies beyond it, so the callers hand over some more on each side and drop it (AudioToMidi.h). Reading weights is all
    that is shared: any number of threads may ask at once. */

namespace tonkori::a2m::nets
{
    class Weights;

    /** Hears notes. In: frames x bands (264) x views (12). Out: frames x 88 keys x 5: the chance that a note starts here,
        is sounding, ends here; how hard it was struck (0..1); the chance that it is the lead. */
    class Notes
    {
    public:
        static constexpr int bands = 264, views = 12, keys = 88, answers = 5;
        explicit Notes (const void* file, std::size_t bytes);
        ~Notes();
        bool ok() const;
        void hear (const float* in, int frames, float* out) const;
        static const Notes& shared();                    // the weights inside the program

    private:
        std::unique_ptr<Weights> w;
    };

    /** Hears drums. In: frames x bands (84) x views (2). Out: frames x 24: for each of the twelve kinds of drum the chance
        that it is struck here, then for each how hard (0..1). */
    class Drums
    {
    public:
        static constexpr int bands = 84, views = 2, kinds = 12, answers = 24;
        explicit Drums (const void* file, std::size_t bytes);
        ~Drums();
        bool ok() const;
        void hear (const float* in, int frames, float* out) const;
        static const Drums& shared();

    private:
        std::unique_ptr<Weights> w;
    };
}
