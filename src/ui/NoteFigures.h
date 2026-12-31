#pragma once

#include <JuceHeader.h>

namespace tonkori::ui
{
    /** The figures of the notes that are chosen in the note editor, for the Inspector: text both ways, one change a step of Undo. */
    class NoteFigures
    {
    public:
        enum class Figure { pitch, vibrato, drift, formant, level, hiss, start, length, fadeIn, fadeOut, slide };
        virtual ~NoteFigures() = default;
        virtual int figuresCount() const = 0;                        // notes that are chosen
        virtual juce::uint32 figuresVersion() const = 0;             // another number when they, or one of them, changed
        virtual juce::String figure (Figure) const = 0;              // "-" when they differ
        virtual bool setFigure (Figure, const juce::String&) = 0;    // false when it cannot be read
    };
}
