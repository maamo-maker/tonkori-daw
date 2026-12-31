// Included by EngineSelfTest.cpp. Audio to MIDI: melody, harmony, drums.

#include "midi/AudioToMidi.h"

namespace a2mtest
{
    namespace tn = tonkori::notes;
    using tonkori::a2m::Event;

    /** Piano-like tone: 12 harmonics falling 1/h, a fast attack and an exponential decay. */
    inline void addTone (juce::AudioBuffer<float>& b, double fs, double start, double end, int midi, float level)
    {
        const double f0 = tn::midiToHz (midi);
        const int s0 = (int) (start * fs), s1 = juce::jmin (b.getNumSamples(), (int) (end * fs));
        for (int i = s0; i < s1; ++i)
        {
            const double t = (i - s0) / fs;
            const double env = juce::jmin (1.0, t / 0.005) * std::exp (-t * 1.2) * juce::jmin (1.0, (end - start - t) / 0.02);
            double v = 0;
            for (int h = 1; h <= 12 && h * f0 < fs * 0.45; ++h) v += std::sin (juce::MathConstants<double>::twoPi * h * f0 * t) / h;
            b.addSample (0, i, (float) (level * env * v));
        }
    }

    inline void addKick (juce::AudioBuffer<float>& b, double fs, double at, float level)
    {
        double ph = 0;
        const int s0 = (int) (at * fs);
        for (int i = 0; i < (int) (0.35 * fs) && s0 + i < b.getNumSamples(); ++i)
        {
            const double t = i / fs;
            const double f = 50.0 + 90.0 * std::exp (-t * 30.0);
            ph += juce::MathConstants<double>::twoPi * f / fs;
            b.addSample (0, s0 + i, (float) (level * std::sin (ph) * std::exp (-t * 9.0) * juce::jmin (1.0, t / 0.001)));
        }
    }

    inline void addSnare (juce::AudioBuffer<float>& b, double fs, double at, float level, juce::Random& r)
    {
        const int s0 = (int) (at * fs);
        double lp = 0, hp = 0, prev = 0;
        for (int i = 0; i < (int) (0.2 * fs) && s0 + i < b.getNumSamples(); ++i)
        {
            const double t = i / fs;
            const double noise = r.nextFloat() * 2.0 - 1.0;
            lp += 0.35 * (noise - lp);                   // gentle low-pass
            hp = 0.9 * (hp + lp - prev); prev = lp;      // and high-pass: wires, ~1-6 kHz
            const double body = std::sin (juce::MathConstants<double>::twoPi * 190.0 * t) * std::exp (-t * 25.0);
            b.addSample (0, s0 + i, (float) (level * (0.8 * body + 1.4 * hp * std::exp (-t * 18.0)) * juce::jmin (1.0, t / 0.001)));
        }
    }

    inline void addHat (juce::AudioBuffer<float>& b, double fs, double at, float level, juce::Random& r)
    {
        const int s0 = (int) (at * fs);
        double prev = 0, hp = 0;
        for (int i = 0; i < (int) (0.06 * fs) && s0 + i < b.getNumSamples(); ++i)
        {
            const double t = i / fs;
            const double noise = r.nextFloat() * 2.0 - 1.0;
            hp = 0.2 * (hp + noise - prev); prev = noise;  // strong high-pass
            b.addSample (0, s0 + i, (float) (level * hp * 2.5 * std::exp (-t * 70.0)));
        }
    }

    struct Expected { double start; int pitch; };

    /** Matches events to expectations: counts found, missing and extra; reports the worst start error. */
    struct Match { int found = 0, missing = 0, extra = 0; double worst = 0; };

    inline Match match (const std::vector<Event>& got, const std::vector<Expected>& want, double tol)
    {
        Match m;
        std::vector<bool> used (got.size(), false);
        for (auto& w : want)
        {
            int best = -1; double bd = tol;
            for (size_t i = 0; i < got.size(); ++i)
                if (! used[i] && got[i].pitch == w.pitch && std::abs (got[i].start - w.start) <= bd) { bd = std::abs (got[i].start - w.start); best = (int) i; }
            if (best >= 0) { used[(size_t) best] = true; ++m.found; m.worst = juce::jmax (m.worst, bd); }
            else ++m.missing;
        }
        for (bool u : used) if (! u) ++m.extra;
        return m;
    }

    inline juce::String describe (const Match& m)
    {
        return juce::String (m.found) + " found, " + juce::String (m.missing) + " missed, " + juce::String (m.extra) + " extra, worst start "
               + juce::String (m.worst * 1000.0, 1) + " ms";
    }
}

static void audioToMidiTests()
{
    using namespace a2mtest;
    namespace a2m = tonkori::a2m;
    const double fs = 48000.0;

    // --- melody: a sung line ---
    {
        auto v = notetest::voice (fs, { { 0.20, 0.70, 60, 0, 0, 0 }, { 0.80, 1.30, 62, 25, 5.5, 0 }, { 1.40, 1.90, 64, 0, 0, 15 },
                                        { 2.00, 2.60, 67, 30, 5.0, 0 }, { 2.70, 3.40, 72, 0, 0, 0 } }, 3.6);
        const auto ev = a2m::melody (v.getReadPointer (0), v.getNumSamples(), fs);
        const auto m = match (ev, { { 0.20, 60 }, { 0.80, 62 }, { 1.40, 64 }, { 2.00, 67 }, { 2.70, 72 } }, 0.04);
        std::cout << "        melody: " << describe (m) << std::endl;
        check (m.found == 5 && m.extra == 0, "Audio to MIDI (melody): every sung note, right pitch, start within 40 ms, nothing extra");
    }

    // --- melody, build 49: what real singers and string players do. A wide vibrato (60-80 cents, 5-6.5 Hz), legato
    //     with no gap, a scoop up into a note, the same note sung twice in a row, and slow drift. Before, vibrato
    //     split every note into semitone pieces and a converted take came out as a scatter of notes. ---
    {
        auto v = notetest::voice (fs, { { 0.20, 0.90, 60, 70, 5.5, 0 }, { 0.90, 1.60, 62, 60, 6.5, 0 }, { 1.60, 2.40, 64, 80, 5.0, 0 },
                                        { 2.40, 3.00, 67, 30, 5.5, 0, -120 }, { 3.00, 3.60, 67, 50, 6.0, 0 }, { 3.60, 4.40, 69, 0, 0, 40 } }, 4.6);
        const auto ev = a2m::melody (v.getReadPointer (0), v.getNumSamples(), fs);
        const auto m = match (ev, { { 0.20, 60 }, { 0.90, 62 }, { 1.60, 64 }, { 2.40, 67 }, { 3.00, 67 }, { 3.60, 69 } }, 0.03);
        std::cout << "        melody, wide vibrato and legato: " << describe (m) << ":";
        for (auto& e : ev) std::cout << " " << e.pitch << "@" << juce::String (e.start, 3) << "-" << juce::String (e.end, 3);
        std::cout << std::endl;
        check (m.found == 6 && m.extra == 0, "Audio to MIDI (melody): wide vibrato, legato, a scoop and a repeated note: six notes, each start within 30 ms (a scoop starts its note), nothing extra");
    }
    {
        // a fast run: sixteenths at 140 bpm (107 ms each), legato, with a light vibrato
        std::vector<notetest::SynthNote> run;
        std::vector<a2mtest::Expected> want;
        const int steps[] = { 60, 62, 64, 65, 67, 69, 71, 72, 71, 69, 67, 65 };
        for (int i = 0; i < 12; ++i)
        {
            const double t = 0.2 + i * 60.0 / 140.0 / 4.0;
            run.push_back ({ t, t + 60.0 / 140.0 / 4.0, (double) steps[i], 20, 6.0, 0 });
            want.push_back ({ t, steps[i] });
        }
        auto v = notetest::voice (fs, run, 1.8);
        const auto ev = a2m::melody (v.getReadPointer (0), v.getNumSamples(), fs);
        const auto m = match (ev, want, 0.035);
        std::cout << "        melody, sixteenths at 140 bpm: " << describe (m) << std::endl;
        check (m.found == 12 && m.extra == 0, "Audio to MIDI (melody): a run of sixteenths at 140 bpm, every note, nothing extra");
    }

    // --- harmony: a progression of piano-like chords ---
    {
        const std::vector<std::pair<double, std::vector<int>>> chords {
            { 0.10, { 60, 64, 67 } },        // C
            { 1.10, { 57, 60, 64 } },        // Am
            { 2.10, { 53, 57, 60 } },        // F
            { 3.10, { 55, 59, 62, 65 } },    // G7
            { 4.10, { 48, 55, 64, 72 } } };  // C, open voicing over two octaves
        juce::AudioBuffer<float> b (1, (int) (5.3 * fs));
        b.clear();
        std::vector<Expected> want;
        for (auto& c : chords)
            for (int p : c.second) { addTone (b, fs, c.first, c.first + 0.95, p, 0.12f); want.push_back ({ c.first, p }); }
        const auto ev = a2m::harmony (b.getReadPointer (0), b.getNumSamples(), fs);
        const auto m = match (ev, want, 0.03);
        std::cout << "        harmony: " << describe (m) << " (" << ev.size() << " notes)" << std::endl;
        for (auto& e : ev)
            if (juce::SystemStats::getEnvironmentVariable ("TK_A2M_DEBUG", {}).isNotEmpty())
                std::cout << "          " << e.pitch << " " << e.start << " - " << e.end << " v" << e.velocity << std::endl;
        check (m.found >= (int) want.size() - 1 && m.extra <= 2, "Audio to MIDI (harmony): chords of 3-4 notes found, start within 30 ms (<= 1 missed, <= 2 extra of 17)");
    }

    // --- drums: two bars of rock beat at 120 BPM, hats on every eighth ---
    {
        juce::Random r (7);
        juce::AudioBuffer<float> b (1, (int) (4.5 * fs));
        b.clear();
        std::vector<Expected> kicks, snares, hats;
        for (int bar = 0; bar < 2; ++bar)
            for (int eighth = 0; eighth < 8; ++eighth)
            {
                const double t = 0.25 + bar * 2.0 + eighth * 0.25;
                addHat (b, fs, t, 0.25f, r); hats.push_back ({ t, 42 });
                if (eighth == 0 || eighth == 4 || eighth == 5) { addKick (b, fs, t, 0.8f); kicks.push_back ({ t, 36 }); }
                if (eighth == 2 || eighth == 6) { addSnare (b, fs, t, 0.5f, r); snares.push_back ({ t, 38 }); }
            }
        const auto ev = a2m::drums (b.getReadPointer (0), b.getNumSamples(), fs);
        std::vector<Event> k, s, h;
        for (auto& e : ev) (e.pitch == 36 ? k : e.pitch == 38 ? s : h).push_back (e);
        const auto mk = match (k, kicks, 0.02), ms = match (s, snares, 0.02), mh = match (h, hats, 0.02);
        std::cout << "        kick: " << describe (mk) << "\n        snare: " << describe (ms) << "\n        hat: " << describe (mh) << std::endl;
        check (mk.found == (int) kicks.size() && mk.extra == 0 && ms.found == (int) snares.size() && ms.extra == 0,
               "Audio to MIDI (drums): every kick and snare, within 20 ms, none invented");
        check (mh.found >= (int) hats.size() - 1 && mh.extra == 0, "Audio to MIDI (drums): the hi-hats too, also those played with a kick or snare");
    }
}

//==============================================================================
// Converting a clip in a session: new track, MIDI clip, instrument; and it plays.
#include "midi/ClipStream.h"

static void convertInEditTests (te::Engine& engine, const juce::File& dir)
{
    using namespace a2mtest;
    namespace a2m = tonkori::a2m;
    const double fs = 48000.0;
    juce::Random r (11);
    juce::AudioBuffer<float> b (2, (int) (2.5 * fs));
    b.clear();
    juce::AudioBuffer<float> mono (1, b.getNumSamples());
    mono.clear();
    for (int i = 0; i < 4; ++i)
    {
        addKick (mono, fs, 0.25 + i * 0.5, 0.8f);
        addHat (mono, fs, 0.5 + i * 0.5, 0.25f, r);
    }
    for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, mono, 0, 0, mono.getNumSamples());
    auto src = dir.getChildFile ("a2m_drums.wav");
    writeWav (src, b, fs, 24);

    auto edit = newEdit (engine, dir, "a2m", 1);
    auto* track = te::getAudioTracks (*edit)[0];
    // the clip starts at 1 s on the timeline: the MIDI must land under it
    auto clip = track->insertWaveClip ("Loop", src, { { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (3.5) } }, false);
    a2m::ClipStream source;
    const bool read = clip != nullptr && a2m::ClipStream::of (*clip, source);
    check (read && source.length == b.getNumSamples() && source.channels == 2, "Convert to MIDI: opens the clip's audio, to be read as it is needed");
    if (! read) return;
    std::vector<a2m::Event> ev;
    a2m::convert (a2m::Kind::drums, source.mono(), source.sampleRate, ev);
    auto* mc = a2m::apply (*clip, a2m::Kind::drums, ev, source.timing());
    check (mc != nullptr && te::getAudioTracks (*edit).size() == 2, "Convert to MIDI: a new track with a MIDI clip");
    if (mc == nullptr) return;
    auto& notes = mc->getSequence().getNotes();
    int kicks = 0, hats = 0;
    double firstKick = 1e9;
    for (auto* n : notes)
    {
        if (n->getNoteNumber() == 36) { ++kicks; firstKick = juce::jmin (firstKick, edit->tempoSequence.toTime (edit->tempoSequence.toBeats (mc->getPosition().getStartOfSource()) + te::toDuration (n->getStartBeat())).inSeconds()); }
        if (n->getNoteNumber() == 42) ++hats;
    }
    std::cout << "        " << notes.size() << " notes: " << kicks << " kicks, " << hats << " hats; first kick at " << juce::String (firstKick, 3) << " s" << std::endl;
    check (kicks == 4 && hats == 4 && notes.size() == 8 && std::abs (firstKick - 1.25) < 0.02,
           "Convert to MIDI: 4 kicks and 4 hats (no snare invented), the first kick at 1.25 s on the timeline");
    auto* newTrack = te::getAudioTracks (*edit)[1];
    auto* sampler = newTrack->pluginList.findFirstPluginOfType<te::SamplerPlugin>();
    check (sampler != nullptr && sampler->getNumSounds() == a2m::drumKinds, "Convert to MIDI: the drum track gets a kit, a sound for every part it can hear (" + juce::String ((int) a2m::drumKinds) + ")");
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);   // the sampler loads its sounds
    auto out = renderTracks (engine, *edit, { newTrack }, dir.getChildFile ("a2m_render.wav"), fs, 4.0);
    float pk = 0;
    for (int c = 0; c < out.getNumChannels(); ++c) pk = juce::jmax (pk, out.getMagnitude (c, 0, out.getNumSamples()));
    float before = out.getNumSamples() > (int) (1.2 * fs) ? out.getMagnitude (0, 0, (int) (1.2 * fs)) : 1.0f;
    std::cout << "        new track renders at " << dbStr (pk) << " (before the first hit: " << dbStr (before) << ")" << std::endl;
    check (pk > 0.05f && pk < 1.0f && before < 1.0e-4f, "Convert to MIDI: the new track plays the drums, from the first hit, without clipping");
}
