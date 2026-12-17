#pragma once
/*  Tonkori's instrument path (Miniatures stage 2, docs/prompts/BUILD64-MINIATURES.md; the audit is
    docs/AUDIT-MINIATURES-STAGE2.md). What every Tonkori instrument shares, written once here:

    - Notes at their exact samples. The block's MIDI is played in order: the voices render up to an event's sample,
      the event takes effect, and rendering goes on from there. A note at sample k sounds from sample k.
    - Tuning: equal temperament, A4 (note 69) at 440 Hz, computed in double.
    - The sustain pedal (CC 64), pitch bend (+/- 2 semitones), the mod wheel (CC 1), channel pressure, all sound off
      (CC 120: every voice fades out over 2 ms, so nothing clicks) and all notes off (CC 123: every voice is released).
    - A voice allocator. A note takes a free voice; with none free, it takes the voice that has sounded longest, which
      fades out over 2 ms in a slot of its own while the new note starts at once. So a stolen voice makes no click and
      the new note is not late.
    - Instruments are Miniatures: the serial, the hands, the face, Exact, Recast, presets as data, 64-bit throughout.
      The input is not used: an instrument's output is its voices.

    Each instrument writes its voices: voiceStart (a note begins), voiceRelease (the key is up and the pedal too),
    voiceRender (adds the voice's samples; returns false when it has fallen silent), and may write renderShared
    (what the voices share and sound through: a body, sympathetic strings). */

#include "Miniature.h"
#include <array>
#include <cmath>

namespace tonkori::fx
{
    class Instrument : public Miniature
    {
    public:
        static inline const juce::String category { "Instruments" };
        static constexpr double bendRange = 2.0;            // semitones each way
        static constexpr double stealFadeSeconds = 0.002;   // a stolen voice, and all sound off

        /** Equal temperament from A4 = 440 Hz, in double: note 69 is 440 Hz exactly, and a fractional note bends. */
        static double noteHz (double note) noexcept { return 440.0 * std::exp2 ((note - 69.0) / 12.0); }

        Instrument (const Info& i, Layout l, int polyphony)
            : Miniature (i, std::move (l)), voices (juce::jlimit (1, maxPolyphony, polyphony))
        {
        }

        /** Voices sounding now (held, sustained, ringing or fading). Audio thread; read elsewhere as a guide only. */
        int soundingVoices() const noexcept { return sounding.load (std::memory_order_relaxed); }
        int polyphony() const noexcept { return voices; }

        /** The note a voice plays, with the bend in force (fractional semitones). */
        double voiceNote (int slot) const noexcept { return (double) slots[(size_t) slot].note + bendNow + nudgeCents * 0.01; }

        /** The self-test's proof of 64 bits on an instrument (which has no input to change by 1e-12): every note
            moved by this many cents. A change of 1e-9 cent reaches the output in proportion only in double. */
        void nudgePitch (double cents) noexcept { nudgeCents = cents; }
        /** Every note's offset now, in cents: the pitch wheel's and the self-test's nudge (for an instrument whose
            pitches are not its keys', as Cantoria's singers). */
        double pitchOffsetCents() const noexcept { return bendNow * 100.0 + nudgeCents; }
        double voiceVelocity (int slot) const noexcept { return slots[(size_t) slot].velocity; }
        /** Whether the key of the voice is down (or held by the pedal). */
        bool voiceGate (int slot) const noexcept { return slots[(size_t) slot].gate; }

        double bend() const noexcept     { return bendNow; }      // semitones
        double modWheel() const noexcept { return modNow; }       // 0 to 1
        double pressure() const noexcept { return pressureNow; }  // 0 to 1
        bool pedalDown() const noexcept  { return pedal; }

    protected:
        static constexpr int maxPolyphony = 64;

        virtual void prepareInstrument (double rate, int maxBlock) = 0;
        /** A note begins in this slot: its sound starts at the next sample rendered. velocity 0 to 1. */
        virtual void voiceStart (int slot, int note, double velocity) = 0;
        /** The key is up (and the pedal): the voice decays as the instrument does. */
        virtual void voiceRelease (int slot) = 0;
        /** Adds n samples of this voice to l and r (both zeroed by the caller). Returns false once silent. */
        virtual bool voiceRender (int slot, double* l, double* r, int n) = 0;
        /** The slot is free again: back to rest. */
        virtual void voiceReset (int slot) { juce::ignoreUnused (slot); }
        /** Before anything in a block sounds: where an instrument reads its hands, so a hand acts in the block it is
            held (renderShared runs after the voices, span by span). */
        virtual void beginBlock (int n) { juce::ignoreUnused (n); }
        /** After the voices, on the mix of them: what they share (a body, open strings). Adds to l and r. */
        virtual void renderShared (double* l, double* r, int n) { juce::ignoreUnused (l, r, n); }
        /** Bend, the mod wheel or pressure moved. */
        virtual void controlsMoved() {}
        /** The whole instrument back to rest (a render starting, a jump). */
        virtual void resetInstrument() {}

        double sampleRate = 48000.0;

        bool notesHoldHands() const override { return false; }    // on an instrument, notes play

        /** A note played by a hand rather than by MIDI (Drumlin's pads), from beginBlock: it starts at the block's first
            sample, as a note-on there would. */
        void handNote (int note, double velocity, bool on) noexcept
        {
            if (on) noteOn (1, juce::jlimit (0, 127, note), juce::jlimit (0.0, 1.0, velocity));
            else noteOff (1, juce::jlimit (0, 127, note));
        }

        void resetState() override
        {
            slots.fill ({});
            for (int s = 0; s < slotCount(); ++s) voiceReset (s);    // only the slots this instrument has
            bendNow = modNow = pressureNow = 0.0;
            pedal = false;
            clock = 0;
            sounding.store (0);
            resetInstrument();
        }

    private:
        struct Slot
        {
            bool active = false, gate = false, sustained = false, fading = false;
            int note = -1, channel = 1;
            double velocity = 0.0, fade = 1.0, fadeStep = 0.0;
            juce::int64 started = 0;
        };

        const int voices;
        std::array<Slot, (size_t) (2 * maxPolyphony)> slots {};    // twice the voices: room for those fading out
        std::vector<double> tmpL, tmpR;
        double bendNow = 0.0, modNow = 0.0, pressureNow = 0.0, nudgeCents = 0.0;
        bool pedal = false;
        juce::int64 clock = 0;
        std::atomic<int> sounding { 0 };

        int slotCount() const noexcept { return 2 * voices; }

        void prepareMiniature (double rate, int maxBlock, int channels) final
        {
            juce::ignoreUnused (channels);
            sampleRate = rate;
            tmpL.assign ((size_t) juce::jmax (16, maxBlock), 0.0);
            tmpR.assign ((size_t) juce::jmax (16, maxBlock), 0.0);
            mono.assign ((size_t) juce::jmax (16, maxBlock), 0.0);
            prepareInstrument (rate, maxBlock);
            resetState();
        }

        void startFade (Slot& s) noexcept
        {
            if (s.fading) return;
            s.fading = true;
            s.gate = s.sustained = false;
            s.fadeStep = 1.0 / juce::jmax (1.0, stealFadeSeconds * sampleRate);
        }

        int heldVoices() const noexcept
        {
            int n = 0;
            for (int i = 0; i < slotCount(); ++i) n += slots[(size_t) i].active && ! slots[(size_t) i].fading;
            return n;
        }

        void noteOn (int channel, int note, double velocity) noexcept
        {
            // the same key again: the voice it held fades, and the note starts afresh in a slot of its own
            for (int i = 0; i < slotCount(); ++i)
            {
                auto& s = slots[(size_t) i];
                if (s.active && ! s.fading && s.note == note && s.channel == channel) startFade (s);
            }
            // at the polyphony: the longest-sounding voice fades (one already released first)
            if (heldVoices() >= voices)
            {
                int pick = -1;
                for (int pass = 0; pass < 2 && pick < 0; ++pass)
                    for (int i = 0; i < slotCount(); ++i)
                    {
                        auto& s = slots[(size_t) i];
                        if (! s.active || s.fading || (pass == 0 && s.gate)) continue;
                        if (pick < 0 || s.started < slots[(size_t) pick].started) pick = i;
                    }
                if (pick >= 0) startFade (slots[(size_t) pick]);
            }
            int free = -1;
            for (int i = 0; i < slotCount() && free < 0; ++i) if (! slots[(size_t) i].active) free = i;
            if (free < 0)
            {
                // every slot busy (voices fading too): the one fading longest is cut (rare: twice the voices at once)
                for (int i = 0; i < slotCount(); ++i)
                    if (slots[(size_t) i].fading && (free < 0 || slots[(size_t) i].fade < slots[(size_t) free].fade)) free = i;
                if (free < 0) return;
                voiceReset (free);
            }
            auto& s = slots[(size_t) free];
            s = {};
            s.active = s.gate = true;
            s.note = note;
            s.channel = channel;
            s.velocity = velocity;
            s.started = ++clock;
            voiceStart (free, note, velocity);
        }

        void noteOff (int channel, int note) noexcept
        {
            for (int i = 0; i < slotCount(); ++i)
            {
                auto& s = slots[(size_t) i];
                if (! s.active || s.fading || ! s.gate || s.note != note || s.channel != channel) continue;
                if (pedal) { s.sustained = true; continue; }
                s.gate = false;
                voiceRelease (i);
            }
        }

        void handle (const juce::MidiMessage& m) noexcept
        {
            if (m.isNoteOn())                 noteOn (m.getChannel(), m.getNoteNumber(), m.getFloatVelocity());
            else if (m.isNoteOff())           noteOff (m.getChannel(), m.getNoteNumber());
            else if (m.isSustainPedalOn())    pedal = true;
            else if (m.isSustainPedalOff())
            {
                pedal = false;
                for (int i = 0; i < slotCount(); ++i)
                {
                    auto& s = slots[(size_t) i];
                    if (s.active && ! s.fading && s.sustained) { s.sustained = s.gate = false; voiceRelease (i); }
                }
            }
            else if (m.isPitchWheel())
            {
                bendNow = (m.getPitchWheelValue() - 8192) / (m.getPitchWheelValue() >= 8192 ? 8191.0 : 8192.0) * bendRange;
                controlsMoved();
            }
            else if (m.isControllerOfType (1))   { modNow = m.getControllerValue() / 127.0; controlsMoved(); }
            else if (m.isChannelPressure())      { pressureNow = m.getChannelPressureValue() / 127.0; controlsMoved(); }
            else if (m.isAllSoundOff())
            {
                for (auto& s : slots) if (s.active) startFade (s);
            }
            else if (m.isAllNotesOff())
            {
                pedal = false;
                for (int i = 0; i < slotCount(); ++i)
                {
                    auto& s = slots[(size_t) i];
                    if (s.active && ! s.fading && (s.gate || s.sustained)) { s.gate = s.sustained = false; voiceRelease (i); }
                }
            }
        }

        void renderSpan (double* L, double* R, int n) noexcept
        {
            if (n <= 0) return;
            for (int i = 0; i < slotCount(); ++i)
            {
                auto& s = slots[(size_t) i];
                if (! s.active) continue;
                std::fill (tmpL.begin(), tmpL.begin() + n, 0.0);
                std::fill (tmpR.begin(), tmpR.begin() + n, 0.0);
                const bool alive = voiceRender (i, tmpL.data(), tmpR.data(), n);
                if (! s.fading)
                {
                    for (int k = 0; k < n; ++k) { L[k] += tmpL[(size_t) k]; R[k] += tmpR[(size_t) k]; }
                }
                else
                {
                    // a raised-cosine fade to silence: no corner at its start or its end
                    double f = s.fade;
                    for (int k = 0; k < n; ++k)
                    {
                        f = juce::jmax (0.0, f - s.fadeStep);
                        const double g = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * f);
                        L[k] += tmpL[(size_t) k] * g;
                        R[k] += tmpR[(size_t) k] * g;
                    }
                    s.fade = f;
                }
                if (! alive || (s.fading && s.fade <= 0.0)) { s = {}; voiceReset (i); }
            }
            renderShared (L, R, n);
        }

        void render (juce::AudioBuffer<double>& io) final
        {
            const int n = io.getNumSamples();
            if ((int) tmpL.size() < n) { io.clear(); return; }      // larger than prepared: never on the audio thread
            for (int c = 0; c < io.getNumChannels(); ++c) io.clear (c, 0, n);
            beginBlock (n);
            double* L = io.getWritePointer (0);
            double* R = io.getNumChannels() > 1 ? io.getWritePointer (1) : tmpMono (n);
            int pos = 0;
            if (auto* midi = blockMidi())
                for (const auto meta : *midi)
                {
                    const int at = juce::jlimit (0, n, meta.samplePosition);
                    if (at > pos) { renderSpan (L + pos, R + pos, at - pos); pos = at; }
                    handle (meta.getMessage());
                }
            if (pos < n) renderSpan (L + pos, R + pos, n - pos);
            if (io.getNumChannels() == 1) for (int k = 0; k < n; ++k) L[k] = 0.5 * (L[k] + R[k]);
            int count = 0;
            for (int i = 0; i < slotCount(); ++i) count += slots[(size_t) i].active;
            sounding.store (count, std::memory_order_relaxed);
        }

        std::vector<double> mono;     // the right side of a mono track, folded in at the end
        double* tmpMono (int n)
        {
            std::fill (mono.begin(), mono.begin() + n, 0.0);     // n is within the prepared size (checked above)
            return mono.data();
        }
    };
}
