#pragma once

#include "midi/MidiEdits.h"
#include "model/Overwrite.h"

/*  A MIDI clip's own time, edited from inside it (editing feel, 2): the part that repeats, its start and end, and time taken
    out, put in or doubled with everything in it (notes with their expression, controllers, system messages). Times are beats
    of the clip's content, as its notes have them. Every change is in the open step of Undo. */

namespace tonkori::midi
{
    /** Where the clip's content sounds in the session: from where it begins, or, when it repeats, from the first time round. */
    inline double clipStartBeat (te::MidiClip& c) { return c.edit.tempoSequence.toBeats (c.getPosition().getStart()).inBeats(); }
    inline double clipEndBeat (te::MidiClip& c)   { return c.edit.tempoSequence.toBeats (c.getPosition().getEnd()).inBeats(); }

    /** The part of the content that repeats, or nothing when it plays once. */
    inline std::optional<juce::Range<double>> loopOf (te::MidiClip& c)
    {
        if (! c.isLooping()) return {};
        const double a = c.getLoopStartBeats().inBeats();
        return juce::Range<double> (a, a + c.getLoopLengthBeats().inBeats());
    }

    /** The content heard in the clip as it lies in the session: its loop, or from its start to its end. */
    inline juce::Range<double> heard (te::MidiClip& c)
    {
        if (auto l = loopOf (c)) return *l;
        return { toContent (c, clipStartBeat (c)), toContent (c, clipEndBeat (c)) };
    }

    inline void placeContent (te::MidiClip& c, double contentBeatAtStart)
    {
        auto& ts = c.edit.tempoSequence;
        const auto pos = c.getPosition();
        c.setPosition ({ pos.time, pos.getStart() - ts.toTime (te::BeatPosition::fromBeats (clipStartBeat (c) - contentBeatAtStart)) });
    }

    /** The clip repeats this part of itself for as long as it lies in the session. It sounds as it did at its start. */
    inline void setLoop (te::MidiClip& c, juce::Range<double> content)
    {
        const double a = juce::jmax (0.0, content.getStart()), length = juce::jmax (1.0 / 64.0, content.getEnd() - a);
        const bool was = c.isLooping();
        c.setLoopRangeBeats ({ te::BeatPosition::fromBeats (a), te::BeatPosition::fromBeats (a + length) });
        if (! was) c.setOffset ({});                         // from here on the offset counts from the loop's start
    }

    /** It plays once again: what it began with it still begins with, and it lies as long as it did. */
    inline void loopOff (te::MidiClip& c)
    {
        const auto l = loopOf (c);
        if (! l) return;
        const double from = l->getStart() + std::fmod (c.getOffsetInBeats().inBeats(), l->getLength());
        c.setLoopRangeBeats ({});
        placeContent (c, from);
    }

    //==============================================================================
    /** The clip longer or shorter in the session by so many beats; longer, it covers what follows it by the session's rule. */
    inline void lengthen (te::MidiClip& c, double beats)
    {
        auto& ts = c.edit.tempoSequence;
        const auto end = ts.toTime (te::BeatPosition::fromBeats (juce::jmax (clipStartBeat (c) + 1.0 / 64.0, clipEndBeat (c) + beats)));
        c.setEnd (end, true);
        if (beats > 0) tonkori::overwrite::applyDrop ({ &c }, tonkori::overwrite::sessionDropMode (c.edit));
    }

    /** Everything from a beat on, later (or earlier) by so many. */
    inline void shiftFrom (te::MidiClip& c, double from, double by)
    {
        auto& seq = c.getSequence();
        auto moved = [&] (te::BeatPosition b) { return te::BeatPosition::fromBeats (b.inBeats() + by); };
        for (auto* n : allNotes (c)) if (start (n) >= from - 1.0e-9) set (c, n, start (n) + by, length (n));
        std::vector<te::MidiControllerEvent*> cc;
        for (auto* e : seq.getControllerEvents()) if (e->getBeatPosition().inBeats() >= from - 1.0e-9) cc.push_back (e);
        for (auto* e : cc) e->setBeatPosition (moved (e->getBeatPosition()), um (c));
        std::vector<te::MidiSysexEvent*> sx;
        for (auto* e : seq.getSysexEvents()) if (e->getBeatPosition().inBeats() >= from - 1.0e-9) sx.push_back (e);
        for (auto* e : sx) e->setBeatPosition (moved (e->getBeatPosition()), um (c));
    }

    /** A note over this beat becomes two that meet there, each with its own part of the expression. */
    inline void cutAt (te::MidiClip& c, double beat) { splitAt (c, {}, beat); }

    /** Notes that begin in a range, and the controllers and messages in it, taken out. */
    inline void clearAll (te::MidiClip& c, juce::Range<double> r)
    {
        auto& seq = c.getSequence();
        clearRange (c, r);
        auto in = [&r] (te::BeatPosition b) { return b.inBeats() >= r.getStart() - 1.0e-9 && b.inBeats() < r.getEnd() - 1.0e-9; };
        std::vector<te::MidiControllerEvent*> cc;
        for (auto* e : seq.getControllerEvents()) if (in (e->getBeatPosition())) cc.push_back (e);
        for (auto* e : cc) seq.removeControllerEvent (*e, um (c));
        std::vector<te::MidiSysexEvent*> sx;
        for (auto* e : seq.getSysexEvents()) if (in (e->getBeatPosition())) sx.push_back (e);
        for (auto* e : sx) seq.removeSysExEvent (*e, um (c));
    }

    /** What is heard (the loop, or the clip from its start to its end) after time was put in at a beat, or taken out from there:
        it goes with its notes. Time from outside it moves it and leaves it as long as it was. `from`: for time that was
        doubled, where that began: what was heard of it is heard twice. */
    inline void heardAfter (te::MidiClip& c, double at, double by, std::optional<double> from = {})
    {
        const auto was = heard (c);
        double a = was.getStart(), b = was.getEnd();
        if (by >= 0)
        {
            if (at < a - 1.0e-9) a += by;
            if (from.value_or (at) < b - 1.0e-9 || std::abs (at - b) < 1.0e-9) b += by;
        }
        else
        {
            const double end = at - by;                            // [at, end) is gone
            auto without = [&] (double x) { return x <= at ? x : x >= end ? x + by : at; };
            a = without (a); b = without (b);
        }
        if (c.isLooping()) { if (b - a > 1.0 / 64.0) setLoop (c, { a, b }); return; }
        if (std::abs (a - was.getStart()) > 1.0e-9) placeContent (c, a);
        if (const double longer = (b - a) - was.getLength(); std::abs (longer) > 1.0e-9) lengthen (c, longer);
    }

    /** Nothing lies before a clip's first beat: a time selected from further left begins there. */
    inline juce::Range<double> inContent (juce::Range<double> r) { return { juce::jmax (0.0, r.getStart()), juce::jmax (0.0, r.getEnd()) }; }

    /** Empty time put in: what begins there or after it moves on, a note over the place is cut there. */
    inline void insertTime (te::MidiClip& c, double at, double beats)
    {
        if (beats <= 0) return;
        at = juce::jmax (0.0, at);
        cutAt (c, at);
        shiftFrom (c, at, beats);
        heardAfter (c, at, beats);
    }

    /** Time taken out with what is in it; what follows moves up. A note reaching into it is cut at its edge. */
    inline void deleteTime (te::MidiClip& c, juce::Range<double> r)
    {
        r = inContent (r);
        if (r.getLength() <= 0) return;
        cutAt (c, r.getStart());
        cutAt (c, r.getEnd());
        clearAll (c, r);
        shiftFrom (c, r.getEnd(), -r.getLength());
        heardAfter (c, r.getStart(), -r.getLength());
    }

    /** What is in this time again, straight after it; what followed moves on. Gives the notes made. */
    inline Notes duplicateTime (te::MidiClip& c, juce::Range<double> r)
    {
        Notes made;
        r = inContent (r);
        const double by = r.getLength();
        if (by <= 0) return made;
        auto& seq = c.getSequence();
        cutAt (c, r.getEnd());
        shiftFrom (c, r.getEnd(), by);
        for (auto* n : allNotes (c))
        {
            const double a = start (n), b = a + length (n);
            if (b <= r.getStart() + 1.0e-6 || a >= r.getEnd() - 1.0e-6) continue;
            const double from = juce::jmax (a, r.getStart());             // (a note that began before it: the part inside)
            auto* m = tonkori::mpe::copyNote (seq, *n, te::BeatPosition::fromBeats (a + by), um (c));
            if (m == nullptr) continue;
            if (from > a)
            {
                // the first part goes; the rest has the expression from there on
                if (auto* rest = tonkori::mpe::copyNote (seq, *m, te::BeatPosition::fromBeats (from + by), um (c)))
                {
                    tonkori::mpe::splitExpression (*m, *rest, from - a, um (c));
                    set (c, rest, from + by, b - from);
                    seq.removeNote (*m, um (c));
                    m = rest;
                }
            }
            made.push_back (m);
        }
        std::vector<te::MidiControllerEvent*> cc;
        for (auto* e : seq.getControllerEvents()) if (r.contains (e->getBeatPosition().inBeats())) cc.push_back (e);
        for (auto* e : cc) if (auto* m = seq.addControllerEvent (*e, um (c))) m->setBeatPosition (te::BeatPosition::fromBeats (e->getBeatPosition().inBeats() + by), um (c));
        std::vector<te::MidiSysexEvent*> sx;
        for (auto* e : seq.getSysexEvents()) if (r.contains (e->getBeatPosition().inBeats())) sx.push_back (e);
        for (auto* e : sx) seq.addSysExEvent (e->getMessage(), te::BeatPosition::fromBeats (e->getBeatPosition().inBeats() + by), um (c));
        heardAfter (c, r.getEnd(), by, r.getStart());
        return made;
    }

    /** Only this time is kept: the rest of the content goes. A clip that plays once then lies just there, and never reaches
        further than it did; one that repeats repeats this. */
    inline void crop (te::MidiClip& c, juce::Range<double> r)
    {
        r = inContent (r);
        if (! c.isLooping() && heard (c).intersects (r)) r = r.getIntersectionWith (heard (c));
        if (r.getLength() <= 0) return;
        auto& ts = c.edit.tempoSequence;
        cutAt (c, r.getStart());
        cutAt (c, r.getEnd());
        clearAll (c, { -1.0e6, r.getStart() });
        clearAll (c, { r.getEnd(), 1.0e6 });
        if (c.isLooping()) { setLoop (c, r); return; }
        const double a = toEdit (c, r.getStart()), b = toEdit (c, r.getEnd());
        c.setPosition ({ { ts.toTime (te::BeatPosition::fromBeats (a)), ts.toTime (te::BeatPosition::fromBeats (b)) }, {} });
        placeContent (c, r.getStart());
    }
}
