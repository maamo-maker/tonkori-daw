#include "Nomos.h"
#include "FxProcessors.h"

/*  Nomos: the processor (Nomos.h says what it is; NomosDsp.h is what it plays; NomosPanel.cpp is its window). */

namespace tonkori::fx
{
    namespace no = nomos;

    //==============================================================================
    const std::array<const char*, no::numSettings>& Nomos::ids()
    {
        static const std::array<const char*, no::numSettings> list {
            "wave", "frame", "cycle", "nudgeX", "nudgeY",
            "vel", "len", "swing", "form", "again", "run",
            "gate", "gateSteps", "gateRate",
            "tie", "tieSteps", "tieRate",
            "frameSteps", "frameRate", "frameSmooth",
            "modSteps", "modRate", "modTo",
            "root", "scale", "octave", "low", "high", "input",
            "tongue", "tongueB", "blend", "speak", "follow", "outside", "pace", "breath", "take", "ownScale", "process", "voices", "bend",
            "f1", "f2", "f3", "f4", "f5", "f6", "f7", "f8", "f9", "f10", "f11", "f12", "f13", "f14", "f15", "f16",
            "m1", "m2", "m3", "m4", "m5", "m6", "m7", "m8", "m9", "m10", "m11", "m12", "m13", "m14", "m15", "m16" };
        return list;
    }

    Info Nomos::info()
    {
        Info i { "note.nomos", "Nomos", "Instruments", "Tonkori original", "The shape of a wave becomes a melody, spoken in the language of a musician" };
        i.kind = Info::Kind::noteTool;
        i.hasInOut = false;
        i.width = 1180; i.height = 736;
        return i;
    }

    namespace
    {
        juce::String stepsText (float v, int)
        {
            const auto m = (unsigned) juce::roundToInt (v); juce::String s;
            for (int i = 0; i < 16; ++i) { if (i > 0 && i % 4 == 0) s << " "; s << (((m >> i) & 1u) != 0 ? "x" : "."); }
            return s;
        }
        juce::String noteText (float v, int) { return juce::MidiMessage::getMidiNoteName (juce::roundToInt (v), true, true, 4); }
        juce::String signedPct (float v, int) { return (v > 0.05f ? "+" : "") + tonkori::numbers::upTo (v, 1) + " %"; }
        template <typename List> juce::StringArray names (const List& list) { juce::StringArray s; for (auto& x : list) s.add (juce::String::fromUTF8 (x.name)); return s; }
    }

    Layout Nomos::layout()
    {
        Layout l;
        auto pct = [&] (const char* id, const char* name, float def) { l.add (floatParam (id, name, { 0.0f, 100.0f, 0.1f }, def, pctText, "%")); };
        auto whole = [&] (const char* id, const char* name, float lo, float hi, float def, std::function<juce::String (float, int)> text = {})
        {
            l.add (floatParam (id, name, { lo, hi, 1.0f }, def, text != nullptr ? std::move (text) : [] (float v, int) { return juce::String (juce::roundToInt (v)); }));
        };
        juce::StringArray waves; for (auto* w : no::waveNames) waves.add (w);
        for (int i = 1; i <= imports; ++i) waves.add ("Imported " + juce::String (i));
        const auto rates = names (no::rates);

        l.add (choiceParam ("wave", "Wave", waves, 9));
        pct ("frame", "Frame", 30.0f);
        l.add (choiceParam ("cycle", "Cycle", names (no::cycles), 5));
        l.add (floatParam ("nudgeX", "Nudge across", { -50.0f, 50.0f, 0.1f }, 0.0f, signedPct, "%"));
        l.add (floatParam ("nudgeY", "Nudge up", { -100.0f, 100.0f, 0.1f }, 0.0f, signedPct, "%"));

        pct ("vel", "Velocity", 80.0f);
        l.add (floatParam ("len", "Gate length", { 1.0f, 100.0f, 0.1f }, 80.0f, pctText, "%"));
        l.add (floatParam ("swing", "Swing", { 50.0f, 75.0f, 0.1f }, 50.0f, [] (float v, int) { return v < 50.05f ? juce::String ("straight") : tonkori::numbers::upTo (v, 1) + " %"; }, "%"));
        l.add (choiceParam ("form", "Form", { "1 bar", "2 bars", "4 bars", "8 bars", "16 bars" }, 2));
        l.add (choiceParam ("again", "Again", { "once", "twice", "4 times", "8 times", "for ever" }, 1));
        l.add (boolParam ("run", "Run", false));

        whole ("gate", "Gate steps", 0.0f, 65535.0f, (float) 0b0110'1101'0110'1101, stepsText);
        whole ("gateSteps", "Gate length in steps", 2.0f, 16.0f, 16.0f);
        l.add (choiceParam ("gateRate", "Gate rate", rates, 11));
        whole ("tie", "Tie steps", 0.0f, 65535.0f, (float) 0b0100'0000'0000'1000, stepsText);
        whole ("tieSteps", "Tie length in steps", 2.0f, 16.0f, 16.0f);
        l.add (choiceParam ("tieRate", "Tie rate", rates, 11));
        whole ("frameSteps", "Frame length in steps", 2.0f, 16.0f, 8.0f);
        l.add (choiceParam ("frameRate", "Frame rate", rates, 2));
        l.add (boolParam ("frameSmooth", "Frame smooth", true));
        whole ("modSteps", "Mod length in steps", 2.0f, 16.0f, 16.0f);
        l.add (choiceParam ("modRate", "Mod rate", rates, 11));
        l.add (choiceParam ("modTo", "Mod to", { "Velocity", "Probability", "Gate length" }, 1));

        l.add (choiceParam ("root", "Root", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 2));
        l.add (choiceParam ("scale", "Scale", names (no::scales), 2));
        l.add (floatParam ("octave", "Octave", { -3.0f, 3.0f, 1.0f }, 0.0f, [] (float v, int) { const int o = juce::roundToInt (v); return (o > 0 ? "+" : "") + juce::String (o); }));
        whole ("low", "Lowest note", 0.0f, 127.0f, 50.0f, noteText);
        whole ("high", "Highest note", 0.0f, 127.0f, 81.0f, noteText);
        l.add (choiceParam ("input", "MIDI in", { "Pass through", "Transpose before", "Transpose after", "Memory keys", "Quantizer" }, 0));

        juce::StringArray tongues; for (auto& t : no::tongues) tongues.add (juce::String::fromUTF8 (t.name));
        l.add (choiceParam ("tongue", "Tongue", tongues, tongueNamed ("hamlet")));
        l.add (choiceParam ("tongueB", "Second tongue", tongues, tongueNamed ("alton")));
        pct ("blend", "Blend", 0.0f);
        pct ("speak", "Speak", 50.0f);
        pct ("follow", "Follow", 45.0f);
        pct ("outside", "Outside", 50.0f);
        l.add (choiceParam ("pace", "Pace", { "With the tempo", "As played", "Half time", "Double time" }, 0));
        l.add (floatParam ("breath", "Breath", { 0.0f, 200.0f, 0.1f }, 100.0f, pctText, "%"));
        whole ("take", "Take", 1.0f, 999.0f, 1.0f);
        l.add (boolParam ("ownScale", "Its own scale", true));
        l.add (choiceParam ("process", "Process", { "Off", "First tongue", "Second tongue" }, 1));
        l.add (boolParam ("voices", "All voices", true));
        pct ("bend", "Bend", 0.0f);
        for (int i = 1; i <= 16; ++i) pct (("f" + std::to_string (i)).c_str(), ("Frame step " + std::to_string (i)).c_str(), 0.0f);
        for (int i = 1; i <= 16; ++i) pct (("m" + std::to_string (i)).c_str(), ("Mod step " + std::to_string (i)).c_str(), 100.0f);
        return l;
    }

    int Nomos::tongueNamed (const char* key) noexcept
    {
        for (int i = 0; i < no::numTongues; ++i) if (std::strcmp (no::tongues[i].key, key) == 0) return i;
        return 0;
    }

    //==============================================================================
    Nomos::Nomos() : Processor (info(), layout()), score (std::make_unique<no::Score>())
    {
        no::WaveReach::get();                                     // made here, not on the audio thread
        for (size_t k = 0; k < live.size(); ++k) live[k] = rawPtr (ids()[k]);
        bypassNow = rawPtr ("bypass");
        for (auto& u : used) u.store (false);
        for (auto& w : imported) w.store (nullptr);
        out.ensureSize (32768);
        settings.v = valuesNow();
    }
    Nomos::~Nomos() { settler.cancelPendingUpdate(); }

    std::unique_ptr<Processor> makeNomos() { return std::make_unique<Nomos>(); }
    Info nomosInfo()                       { return Nomos::info(); }

    Nomos::Values Nomos::valuesNow() const noexcept
    {
        Values v {};
        for (size_t k = 0; k < live.size(); ++k) v[k] = live[k]->load (std::memory_order_relaxed);
        return v;
    }

    void Nomos::prepare (double rate, int, int)
    {
        fs = rate;
        out.ensureSize (32768);
        resetState();
    }

    void Nomos::resetState()
    {
        soundingCount = 0; depth.fill (0); down.fill (false); orderCount = 0;
        settings.keys = 0; settings.transpose = 0; settings.lowestKey = 60;
        running = false; dirty = true; made = std::numeric_limits<std::int64_t>::min(); next = 0; free = 0.0; expected = 0.0;
        bendNow = bendTo = bendStep = 0.0; bendSent = 8192; bendWait = 0;
        keysMoved();
    }

    void Nomos::readValues() noexcept
    {
        Values v;
        if (overriding.load()) { const juce::SpinLock::ScopedLockType sl (memoryLock); v = recalled; }
        else v = valuesNow();
        if (std::memcmp (v.data(), settings.v.data(), sizeof (Values)) != 0) { settings.v = v; dirty = true; }
        for (size_t i = 0; i < imported.size(); ++i)
            if (auto* w = imported[i].load(); w != settings.imported[i]) { settings.imported[i] = w; dirty = true; }
        if (const int in = settings.whole (no::kInput); in != inputWas)
        {
            inputWas = in; down.fill (false); orderCount = 0; keysMoved();
        }
    }

    //==============================================================================
    // The block
    void Nomos::play (int n)
    {
        auto* midi = blockMidi();
        readValues();
        double ppq = 0.0, bar = settings.beatsPerBar; bool rolling = false, known = false;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                rolling = pos->getIsPlaying();
                if (auto b = pos->getBpm()) if (*b > 1.0) tempo = *b;
                if (auto ts = pos->getTimeSignature()) if (ts->numerator > 0 && ts->denominator > 0) bar = ts->numerator * 4.0 / ts->denominator;
                if (auto p = pos->getPpqPosition()) { ppq = *p; known = true; }
                else if (auto t = pos->getTimeInSeconds()) { ppq = *t * tempo / 60.0; known = true; }
            }
        rolling = rolling && known;
        const double per = tempo / (60.0 * fs);
        if (bar != settings.beatsPerBar || tempo != settings.tempo) { settings.beatsPerBar = bar; settings.tempo = tempo; dirty = true; }
        const bool off = bypassNow->load() > 0.5f, free_ = ! rolling && settings.on (no::kRun);
        if (free_) ppq = free;
        const bool runs = (rolling || free_) && ! off;

        out.clear();
        // stopped, started, or somewhere else than where the last block ended: what sounds is let go
        if (runs != running || (runs && std::abs (ppq - expected) > 0.02)) { allOff (0); running = runs; dirty = true; }

        int pos = 0;
        if (midi != nullptr)
            for (const auto meta : *midi)
            {
                const auto m = meta.getMessage();
                const int at = juce::jlimit (0, n, meta.samplePosition);
                if (off) { out.addEvent (m, at); continue; }
                if (at > pos && runs) advance (pos, at, ppq, per);
                pos = juce::jmax (pos, at);
                handle (m, juce::jmin (at, juce::jmax (0, n - 1)));
            }
        if (runs && pos < n) advance (pos, n, ppq, per);
        expected = ppq + n * per;
        free = free_ ? expected : 0.0;
        if (midi != nullptr) { midi->clear(); midi->addEvents (out, 0, n, 0); }

        shownPpq.store (runs ? expected : (rolling ? ppq : 0.0)); shownBar.store (bar); shownTempo.store (tempo); shownRunning.store (runs); { const double q = juce::jmax (0.25, settings.cycleLength()), w = (runs ? expected : 0.0) / q; tell (0, runs ? 1 : 0); tell (1, w - std::floor (w)); }
        shownChapter.store ((std::int64_t) std::floor ((runs ? expected : ppq) / settings.chapterLength() + 1.0e-9));
    }

    void Nomos::advance (int from, int to, double ppqAt0, double per)
    {
        bendAt = from;
        double p = ppqAt0 + from * per; const double stop = ppqAt0 + to * per;
        auto sampleAt = [&] (double t) { return juce::jlimit (from, to - 1, (int) std::ceil ((t - ppqAt0) / per - 1.0e-4)); };
        const double L = settings.chapterLength();
        for (int guard = 0; guard < 64; ++guard)
        {
            const auto chapter = (std::int64_t) std::floor (p / L + 1.0e-9);
            if (dirty || chapter != made)
            {
                score->make (settings, chapter);
                next = score->from (p - 1.0e-6);
                made = chapter; dirty = false;
            }
            const double limit = juce::jmin (stop, ((double) chapter + 1.0) * L);
            for (int g2 = 0; g2 < 100000; ++g2)
            {
                const auto* e = next < score->count && score->events[(size_t) next].on < limit - 1.0e-9 ? &score->events[(size_t) next] : nullptr;
                int first = -1; double at = 1.0e300;
                for (int i = 0; i < soundingCount; ++i) if (sounding[(size_t) i].off < at) { at = sounding[(size_t) i].off; first = i; }
                if (first >= 0 && at < limit - 1.0e-9 && (e == nullptr || at <= e->on + 1.0e-6))
                {
                    // a note that runs into the next is let go once that one has begun
                    if (e != nullptr && sounding[(size_t) first].legato && std::abs (at - e->on) < 1.0e-3 && sounding[(size_t) first].voice == e->voice) {}
                    else { letGo (first, sampleAt (at)); continue; }
                }
                if (e == nullptr) break;
                const int s = sampleAt (e->on);
                bend (bendAt, s);
                sound (*e, s, per);
                ++next;
            }
            if (limit >= stop) break;
            p = limit;
        }
        bend (bendAt, to);
    }

    void Nomos::sound (const no::Event& e, int at, double per)
    {
        // the note it runs on from, if there is one
        int before = -1;
        for (int i = 0; i < soundingCount; ++i) { auto& s = sounding[(size_t) i]; if (s.legato && s.voice == e.voice && std::abs (s.off - e.on) < 1.0e-3) before = i; }
        const double amount = settings.get (no::kBend) * 0.01;
        const bool bends = amount > 0.0 && e.voice == 0;
        if (before >= 0 && sounding[(size_t) before].pitch == e.pitch && ! (bends && e.slide != 0.0))
        {
            // the same note tied to itself goes on
            sounding[(size_t) before].off = e.off; sounding[(size_t) before].legato = e.legato; return;
        }
        if (bends)
        {
            const double rest = e.cents * 0.01 * amount, seconds = juce::jmin (0.14, 0.45 * (e.off - e.on) / (per * fs));
            bendNow = rest + e.slide * amount; bendTo = rest;
            bendStep = e.slide != 0.0 ? (bendTo - bendNow) / juce::jmax (1.0, seconds * fs) : 0.0;
            sendBend (at); bendAt = at; bendWait = 0;
        }
        else if (e.voice == 0 && (bendNow != 0.0 || bendSent != 8192)) { bendNow = bendTo = bendStep = 0.0; sendBend (at); }
        const auto key = (size_t) e.pitch;
        if (depth[key] > 0) out.addEvent (juce::MidiMessage::noteOff (1, e.pitch), at);
        out.addEvent (juce::MidiMessage::noteOn (1, e.pitch, (float) juce::jlimit (0.01, 1.0, e.velocity)), at);
        ++depth[key];
        if (soundingCount >= (int) sounding.size()) { letGo (0, at); if (before > 0) --before; else if (before == 0) before = -1; }
        sounding[(size_t) soundingCount++] = { e.pitch, e.voice, e.off, e.legato };
        if (before >= 0) letGo (before, at);
    }

    void Nomos::letGo (int index, int at)
    {
        const auto key = (size_t) sounding[(size_t) index].pitch;
        if (depth[key] > 0 && --depth[key] == 0) out.addEvent (juce::MidiMessage::noteOff (1, (int) key), at);
        for (int i = index; i + 1 < soundingCount; ++i) sounding[(size_t) i] = sounding[(size_t) i + 1];
        --soundingCount;
    }

    void Nomos::allOff (int at)
    {
        while (soundingCount > 0) letGo (soundingCount - 1, at);
        if (bendSent != 8192) { bendNow = bendTo = bendStep = 0.0; sendBend (at); }
    }

    void Nomos::sendBend (int at)
    {
        const int v = juce::jlimit (0, 16383, 8192 + juce::roundToInt (bendNow / 2.0 * (bendNow >= 0.0 ? 8191.0 : 8192.0)));
        if (v == bendSent) return;
        bendSent = v; out.addEvent (juce::MidiMessage::pitchWheel (1, v), at);
    }

    /** The slide under way, from sample `from` to `to`: a wheel message every 64 samples. */
    void Nomos::bend (int from, int to)
    {
        if (bendStep == 0.0) { bendAt = to; return; }
        for (int s = from; s < to; ++s)
        {
            bendNow += bendStep;
            const bool there = (bendStep > 0.0 && bendNow >= bendTo) || (bendStep < 0.0 && bendNow <= bendTo);
            if (there) { bendNow = bendTo; bendStep = 0.0; sendBend (s); break; }
            if (++bendWait >= 64) { bendWait = 0; sendBend (s); }
        }
        bendAt = to;
    }

    //==============================================================================
    // MIDI in
    void Nomos::handle (const juce::MidiMessage& m, int at)
    {
        const int in = settings.whole (no::kInput);
        if (m.isAllNotesOff() || m.isAllSoundOff()) { down.fill (false); orderCount = 0; passed.fill (false); keysMoved(); allOff (at); out.addEvent (m, at); return; }
        if (! m.isNoteOnOrOff()) { out.addEvent (m, at); return; }
        const int note = m.getNoteNumber();
        if (in == no::inThrough) { passed[(size_t) note] = m.isNoteOn(); out.addEvent (m, at); return; }
        if (m.isNoteOff() && passed[(size_t) note]) { passed[(size_t) note] = false; out.addEvent (m, at); }     // it went through before MIDI in was changed
        if (in == no::inMemory)
        {
            const int slot = note - firstMemoryNote;
            if (! m.isNoteOn() || slot < 0 || slot >= memories || ! used[(size_t) slot].load()) return;          // an empty key is skipped
            {
                const juce::SpinLock::ScopedLockType sl (memoryLock);
                auto v = settings.v;
                for (int k = 0; k < no::numSettings; ++k) if (k != no::kInput && ! locked (no::sectionOf (k))) v[(size_t) k] = memory[(size_t) slot][(size_t) k];
                recalled = v; settings.v = v;
            }
            overriding.store (true); shownMemory.store (slot); dirty = true;
            settler.triggerAsyncUpdate();
            return;
        }
        if (m.isNoteOn())
        {
            if (! down[(size_t) note] && orderCount < (int) order.size()) order[(size_t) orderCount++] = (std::uint8_t) note;
            down[(size_t) note] = true;
        }
        else
        {
            down[(size_t) note] = false;
            for (int i = 0; i < orderCount; ++i) if (order[(size_t) i] == note) { for (int k = i; k + 1 < orderCount; ++k) order[(size_t) k] = order[(size_t) k + 1]; --orderCount; break; }
        }
        keysMoved();
        if (in == no::inQuantizer && settings.keys == 0) allOff (at);
    }

    void Nomos::keysMoved()
    {
        unsigned mask = 0; int lowest = 60; bool any = false;
        for (int k = 0; k < 128; ++k) if (down[(size_t) k]) { mask |= 1u << (k % 12); if (! any) lowest = k; any = true; }
        const int moved = orderCount > 0 ? (int) order[(size_t) orderCount - 1] - 60 : 0;
        if (mask != settings.keys || lowest != settings.lowestKey || moved != settings.transpose) dirty = true;
        settings.keys = mask; settings.lowestKey = lowest; settings.transpose = moved;
        shownKeys.store (mask); shownLowest.store (lowest); shownTranspose.store (moved);
    }

    //==============================================================================
    // Memory keys and padlocks
    bool Nomos::keptOnLoad (const juce::String& id) const
    {
        if (locks.load() == 0) return false;
        for (int k = 0; k < no::numSettings; ++k) if (id == ids()[(size_t) k]) return locked (no::sectionOf (k));
        return false;
    }

    void Nomos::apply (const Values& v, bool all)
    {
        for (int k = 0; k < no::numSettings; ++k)
        {
            if (! all && locked (no::sectionOf (k))) continue;
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (ids()[(size_t) k])))
            {
                const float to = p->convertTo0to1 (v[(size_t) k]);
                if (std::abs (to - p->getValue()) > 1.0e-7f) p->setValueNotifyingHost (to);
            }
        }
    }

    /** A memory key played from MIDI has been sounding since its note; now the controls follow. */
    void Nomos::settle()
    {
        for (int guard = 0; guard < 8 && overriding.load(); ++guard)
        {
            Values v; { const juce::SpinLock::ScopedLockType sl (memoryLock); v = recalled; }
            apply (v, true);
            const juce::SpinLock::ScopedLockType sl (memoryLock);
            if (std::memcmp (v.data(), recalled.data(), sizeof (Values)) == 0) { overriding.store (false); return; }
        }
    }

    void Nomos::storeMemory (int slot)
    {
        if (slot < 0 || slot >= memories) return;
        { const auto v = valuesNow(); const juce::SpinLock::ScopedLockType sl (memoryLock); memory[(size_t) slot] = v; }
        used[(size_t) slot].store (true); shownMemory.store (slot);
    }
    void Nomos::clearMemory (int slot)
    {
        if (slot < 0 || slot >= memories) return;
        used[(size_t) slot].store (false);
        if (shownMemory.load() == slot) shownMemory.store (-1);
    }
    void Nomos::copyMemory (int from, int to)
    {
        if (from < 0 || to < 0 || from >= memories || to >= memories || ! memoryUsed (from)) return;
        { const juce::SpinLock::ScopedLockType sl (memoryLock); memory[(size_t) to] = memory[(size_t) from]; }
        used[(size_t) to].store (true);
    }
    void Nomos::recallMemory (int slot)
    {
        if (slot < 0 || slot >= memories || ! memoryUsed (slot)) return;
        settle();
        Values v; { const juce::SpinLock::ScopedLockType sl (memoryLock); v = memory[(size_t) slot]; }
        v[no::kInput] = live[no::kInput]->load();                 // what MIDI in does is not part of a melody
        apply (v, false);
        shownMemory.store (slot);
    }

    //==============================================================================
    // Dice, Mutate, Clear
    void Nomos::dice (bool small)
    {
        juce::Random r;
        auto v = valuesNow();
        const auto was = v;
        auto pick = [&] (int k, double lo, double hi) { v[(size_t) k] = (float) (lo + (hi - lo) * r.nextDouble()); };
        auto nudge = [&] (int k, double by, double lo, double hi) { v[(size_t) k] = (float) juce::jlimit (lo, hi, v[(size_t) k] + (r.nextDouble() * 2.0 - 1.0) * by); };
        auto one = [&] (int k, std::initializer_list<int> from) { v[(size_t) k] = (float) *(from.begin() + r.nextInt ((int) from.size())); };
        if (small)
        {
            nudge (no::kFrame, 14.0, 0.0, 100.0); nudge (no::kNudgeX, 8.0, -50.0, 50.0); nudge (no::kNudgeY, 12.0, -100.0, 100.0);
            for (int i = 0, n = 1 + r.nextInt (3); i < n; ++i) v[no::kGate] = (float) (((unsigned) juce::roundToInt (v[no::kGate])) ^ (1u << r.nextInt (16)));
            if (r.nextFloat() < 0.6f) v[no::kTie] = (float) (((unsigned) juce::roundToInt (v[no::kTie])) ^ (1u << r.nextInt (16)));
            nudge (no::kF1 + r.nextInt (16), 25.0, 0.0, 100.0); nudge (no::kM1 + r.nextInt (16), 25.0, 0.0, 100.0);
            v[no::kTake] = (float) (1 + r.nextInt (999));
        }
        else
        {
            v[no::kWave] = (float) r.nextInt (no::numWaves); pick (no::kFrame, 0, 100); one (no::kCycle, { 1, 3, 3, 4, 5, 5, 6, 7, 9 }); pick (no::kNudgeX, -50, 50); pick (no::kNudgeY, -30, 30);
            unsigned gate = 0, tie = 0; const float density = 0.45f + 0.45f * r.nextFloat();
            for (int i = 0; i < 16; ++i) { if (r.nextFloat() < (i % 4 == 0 ? density + 0.2f : density)) gate |= 1u << i; if (r.nextFloat() < 0.18f) tie |= 1u << i; }
            v[no::kGate] = (float) (gate | 1u); v[no::kTie] = (float) tie;
            one (no::kGateSteps, { 16, 16, 16, 12, 14, 11, 7, 5 }); one (no::kTieSteps, { 16, 16, 12, 9, 7 }); one (no::kGateRate, { 11, 11, 11, 8, 8, 9 }); one (no::kTieRate, { 11, 11, 8 });
            one (no::kFrameSteps, { 4, 6, 8, 8, 12, 16 }); one (no::kFrameRate, { 0, 2, 2, 5, 5 }); one (no::kModSteps, { 16, 16, 12, 7, 5 }); one (no::kModRate, { 11, 11, 8 }); one (no::kModTo, { 0, 0, 1, 2 });
            for (int i = 0; i < 16; ++i) { pick (no::kF1 + i, 0, r.nextFloat() < 0.5f ? 20.0 : 80.0); pick (no::kM1 + i, 35, 100); }
            v[no::kTongue] = (float) r.nextInt (no::numTongues); v[no::kTongueB] = (float) r.nextInt (no::numTongues); v[no::kBlend] = r.nextFloat() < 0.5f ? 0.0f : (float) r.nextInt (101);
            pick (no::kFollow, 15, 80); one (no::kForm, { 1, 2, 2, 3 }); v[no::kTake] = (float) (1 + r.nextInt (999));
        }
        // what a throw of the dice must not do: move you out of your key, your register, or the way you play it
        for (int k : { no::kRoot, no::kScale, no::kOctave, no::kLow, no::kHigh, no::kInput, no::kRun }) v[(size_t) k] = was[(size_t) k];
        apply (v, false);
    }

    void Nomos::clearLane (no::Section s)
    {
        auto v = valuesNow();
        auto each = [&] (auto&& f) { for (int k = 0; k < no::numSettings; ++k) if (no::sectionOf (k) == s && (k == no::kGate || k == no::kTie || k >= no::kF1)) f (k); };
        if (auto& kept = beforeClear[(size_t) s]; kept != nullptr)
        {
            // cleared, and nothing drawn since: what it held comes back
            bool untouched = true; each ([&] (int k) { untouched = untouched && v[(size_t) k] == (s == no::sMod ? 100.0f : 0.0f); });
            if (untouched) { each ([&] (int k) { v[(size_t) k] = (*kept)[(size_t) k]; }); apply (v, true); kept.reset(); return; }
        }
        beforeClear[(size_t) s] = std::make_unique<Values> (v);
        each ([&] (int k) { v[(size_t) k] = s == no::sMod ? 100.0f : 0.0f; });
        apply (v, true);
    }
    bool Nomos::laneCleared (no::Section s) const { return beforeClear[(size_t) s] != nullptr; }

    //==============================================================================
    // Waves of your own
    int Nomos::keep (std::unique_ptr<no::UserWave> w)
    {
        int place = -1;
        for (int i = 0; i < imports && place < 0; ++i) if (imported[(size_t) i].load() == nullptr) place = i;
        if (place < 0) { place = juce::jlimit (0, imports - 1, juce::roundToInt (live[no::kWave]->load()) - no::numWaves); }     // all full: the one chosen, or the first
        imported[(size_t) place].store (w.get());
        waves.push_back (std::move (w));
        return place;
    }

    juce::String Nomos::importWave (const juce::File& f)
    {
        if (! f.existsAsFile()) return f.getFileName() + " is not there";
        juce::WavAudioFormat format;
        std::unique_ptr<juce::AudioFormatReader> reader (format.createReaderFor (f.createInputStream().release(), true));
        if (reader == nullptr || reader->numChannels < 1) return f.getFileName() + " is not a WAV file";
        constexpr int cycle = 2048;
        const auto length = reader->lengthInSamples;
        if (length < 16) return f.getFileName() + " is empty";
        if (length > (juce::int64) cycle * 4096) return f.getFileName() + " is too long to be a wavetable (cycles of 2,048 samples)";
        const bool single = length % cycle != 0 && length < cycle * 2;
        if (! single && length % cycle != 0) return f.getFileName() + " is not a wavetable: its length is not a number of 2,048-sample cycles";
        juce::AudioBuffer<float> audio ((int) reader->numChannels, (int) length);
        if (! reader->read (&audio, 0, (int) length, 0, true, true)) return f.getFileName() + " could not be read";
        const int from = single ? (int) length : cycle, count = single ? 1 : (int) (length / cycle);
        auto w = std::make_unique<no::UserWave>();
        w->name = f.getFileNameWithoutExtension().toStdString();
        w->frames = juce::jmin (count, no::UserWave::maxFrames);
        w->data.resize ((size_t) w->frames * no::UserWave::points);
        const float* d = audio.getReadPointer (0);
        double peak = 0.0;
        for (int k = 0; k < w->frames; ++k)
        {
            const int frame = w->frames == 1 ? 0 : juce::roundToInt ((double) k * (count - 1) / (w->frames - 1));
            for (int i = 0; i < no::UserWave::points; ++i)
            {
                // the mean of the samples each point stands for
                const int a = (int) ((juce::int64) i * from / no::UserWave::points), b = juce::jmax (a + 1, (int) ((juce::int64) (i + 1) * from / no::UserWave::points));
                double s = 0.0; for (int j = a; j < b; ++j) s += d[(size_t) frame * (size_t) from + (size_t) j];
                const double y = s / (b - a); w->data[(size_t) k * no::UserWave::points + (size_t) i] = y; peak = juce::jmax (peak, std::abs (y));
            }
        }
        if (peak < 1.0e-5) return f.getFileName() + " is silent";
        for (auto& y : w->data) y /= peak;
        const int place = keep (std::move (w));
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter ("wave"))) p->setValueNotifyingHost (p->convertTo0to1 ((float) (no::numWaves + place)));
        return {};
    }
    juce::String Nomos::importedName (int place) const { auto* w = juce::isPositiveAndBelow (place, imports) ? imported[(size_t) place].load() : nullptr; return w != nullptr ? juce::String::fromUTF8 (w->name.c_str()) : juce::String(); }
    int Nomos::importedCount() const { int n = 0; for (auto& w : imported) n += w.load() != nullptr ? 1 : 0; return n; }

    //==============================================================================
    // Kept with the session
    void Nomos::writeMemories (juce::ValueTree& t) const
    {
        t.removeChild (t.getChildWithName ("Memory"), nullptr);
        juce::ValueTree all ("Memory");
        for (int i = 0; i < memories; ++i)
        {
            if (! used[(size_t) i].load()) continue;
            juce::ValueTree k ("Key"); k.setProperty ("place", i, nullptr);
            const auto& v = memory[(size_t) i];
            for (int s = 0; s < no::numSettings; ++s) k.setProperty (ids()[(size_t) s], v[(size_t) s], nullptr);
            all.appendChild (k, nullptr);
        }
        t.appendChild (all, nullptr);
    }
    void Nomos::readMemories (const juce::ValueTree& t)
    {
        const auto all = t.getChildWithName ("Memory");
        for (auto& u : used) u.store (false);
        shownMemory.store (-1);
        const auto base = valuesNow();
        for (auto k : all)
        {
            const int i = k["place"]; if (! juce::isPositiveAndBelow (i, memories)) continue;
            Values v = base;
            for (int s = 0; s < no::numSettings; ++s) if (k.hasProperty (ids()[(size_t) s])) v[(size_t) s] = (float) (double) k[ids()[(size_t) s]];
            { const juce::SpinLock::ScopedLockType sl (memoryLock); memory[(size_t) i] = v; }
            used[(size_t) i].store (true);
        }
    }
    void Nomos::writeImports (juce::ValueTree& t) const
    {
        t.removeChild (t.getChildWithName ("Waves"), nullptr);
        juce::ValueTree all ("Waves");
        for (int i = 0; i < imports; ++i)
            if (auto* w = imported[(size_t) i].load())
            {
                juce::MemoryOutputStream s; for (auto y : w->data) s.writeShort ((short) juce::jlimit (-32767, 32767, juce::roundToInt (y * 32767.0)));
                juce::ValueTree k ("Wave"); k.setProperty ("place", i, nullptr); k.setProperty ("name", juce::String::fromUTF8 (w->name.c_str()), nullptr); k.setProperty ("frames", w->frames, nullptr);
                k.setProperty ("data", s.getMemoryBlock().toBase64Encoding(), nullptr); all.appendChild (k, nullptr);
            }
        t.appendChild (all, nullptr);
    }
    void Nomos::readImports (const juce::ValueTree& t)
    {
        for (auto k : t.getChildWithName ("Waves"))
        {
            const int i = k["place"], frames = k["frames"]; juce::MemoryBlock mb;
            if (! juce::isPositiveAndBelow (i, imports) || frames < 1 || frames > no::UserWave::maxFrames || ! mb.fromBase64Encoding (k["data"].toString())) continue;
            const auto points = (size_t) frames * no::UserWave::points; if (mb.getSize() < points * 2) continue;
            auto w = std::make_unique<no::UserWave>(); w->name = k["name"].toString().toStdString(); w->frames = frames; w->data.resize (points);
            juce::MemoryInputStream s (mb, false); for (auto& y : w->data) y = s.readShort() / 32767.0;
            imported[(size_t) i].store (w.get()); waves.push_back (std::move (w));
        }
    }
    void Nomos::writeExtraState (juce::ValueTree& t) const { t.setProperty ("locks", (int) locks.load(), nullptr); writeMemories (t); writeImports (t); }
    void Nomos::readExtraState (const juce::ValueTree& t)
    {
        locks.store ((std::uint32_t) (int) t.getProperty ("locks", 0));
        overriding.store (false);
        readImports (t); readMemories (t);
    }

    //==============================================================================
    no::Settings Nomos::settingsNow() const
    {
        no::Settings s;
        s.v = valuesNow(); s.beatsPerBar = shownBar.load(); s.tempo = shownTempo.load();
        s.keys = shownKeys.load(); s.lowestKey = shownLowest.load(); s.transpose = shownTranspose.load();
        for (size_t i = 0; i < imported.size(); ++i) s.imported[i] = imported[i].load();
        return s;
    }

    juce::String Nomos::writeLine()
    {
        const auto s = settingsNow(); const auto c = shownChapter.load();
        auto sc = std::make_unique<no::Score>(); sc->make (s, c);
        std::vector<WrittenNote> notes;
        for (int i = 0; i < sc->count; ++i)
        {
            const auto& e = sc->events[(size_t) i];
            // a note tied to itself is one note
            if (! notes.empty() && notes.back().pitch == e.pitch && i > 0 && sc->events[(size_t) i - 1].legato && sc->events[(size_t) i - 1].voice == e.voice && std::abs (sc->events[(size_t) i - 1].off - e.on) < 1.0e-3) { notes.back().length = e.off - sc->start - notes.back().at; continue; }
            notes.push_back ({ e.on - sc->start, juce::jmax (0.02, e.off - e.on), e.pitch, juce::jlimit (1, 127, juce::roundToInt (e.velocity * 127.0)) });
        }
        if (notes.empty()) return "Nomos: nothing to write (is the Gate empty, or MIDI in waiting for keys?)";
        auto& hook = writeNotesHook();
        if (hook == nullptr) return {};
        const auto& t = s.leading();
        return hook (*this, notes, sc->start, sc->end - sc->start, "Nomos " + (s.get (no::kSpeak) > 0.0 ? juce::String::fromUTF8 (t.name) : juce::String (s.whole (no::kWave) < no::numWaves ? no::waveNames[s.whole (no::kWave)] : "wave")));
    }
}
