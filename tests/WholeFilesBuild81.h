#pragma once

// Build 81's own code, which held whole files in memory, kept as it was to compare with: the reference strip, B-format, ADM
// audio, the MXF mix, Tonkori Notes' render and its polyphonic engine (self-test group 243).

#include "../src/engine/ReferenceAB.h"
#include "../src/immersive/AmbiConvert.h"
#include "../src/notes/NotesCore.h"
#include "../src/notes/Poly.h"

namespace build81
{
    namespace tn = tonkori::notes;
    using tn::Analysis; using tn::Note; using tn::planPitch; using tn::planTime; using tn::pitchLeadRef; using tn::hop;

    /** Renders the edits. Returns a buffer the size of `source`; untouched regions are exact copies. */
    inline juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& source, double fs, const Analysis& a, const std::vector<Note>& notes)
    {
        juce::AudioBuffer<float> out (source);
        const int nch = source.getNumChannels(), total = source.getNumSamples();
        const auto pitch = planPitch (a, notes);
        const auto time = planTime (notes);

        // islands of processing: around every note with pitch or time edits
        std::vector<std::pair<double, double>> islands;
        const double pad = 0.06;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];
            if (! n.pitchEdited() && ! n.timeEdited()) continue;
            double s = n.start - pad, e = n.end + pad;
            if (n.timeEdited())
            {
                s = juce::jmin (s, (i > 0 ? notes[i - 1].end : n.start - 0.05) - pad);
                e = juce::jmax (e, (i + 1 < notes.size() ? notes[i + 1].start : n.end + 0.05) + pad);
            }
            s = juce::jmax (0.0, s); e = juce::jmin (total / fs, e);
            if (! islands.empty() && s <= islands.back().second) islands.back().second = juce::jmax (islands.back().second, e);
            else islands.push_back ({ s, e });
        }

        const int fade = (int) (0.010 * fs);
        for (auto [is, ie] : islands)
        {
            const int s0 = (int) (is * fs), s1 = juce::jmin (total, (int) (ie * fs));
            if (s1 - s0 < 4 * hop) continue;
            using RB = RubberBand::RubberBandStretcher;
            const int len = s1 - s0;

            // 1. timing: offline stretch with keyframes on the note boundaries (exact placement)
            juce::AudioBuffer<float> warped (nch, len);
            for (int c = 0; c < nch; ++c) warped.copyFrom (c, 0, source, c, s0, len);
            bool anyTime = false;
            for (auto& [x, y] : time.anchors) if (x > is && x < ie && std::abs (x - y) > 1e-6) anyTime = true;
            if (anyTime)
            {
                RB off ((size_t) fs, (size_t) nch, RB::OptionEngineFiner | RB::OptionFormantPreserved | RB::OptionChannelsTogether);
                off.setExpectedInputDuration ((size_t) len);
                off.setTimeRatio (1.0);
                std::map<size_t, size_t> keys;
                for (auto& [x, y] : time.anchors)
                    if (x > is && x < ie)
                        keys[(size_t) juce::jlimit (0, len, (int) std::round ((x - is) * fs))] = (size_t) juce::jlimit (0, len, (int) std::round ((y - is) * fs));
                off.setKeyFrameMap (keys);
                std::vector<const float*> ip ((size_t) nch);
                for (int c = 0; c < nch; ++c) ip[(size_t) c] = source.getReadPointer (c, s0);
                off.study (ip.data(), (size_t) len, true);
                juce::AudioBuffer<float> got (nch, len + 16384);
                got.clear();
                int pos = 0;
                std::vector<float*> op ((size_t) nch);
                auto drain = [&]
                {
                    for (int av = (int) off.available(); av > 0; av = (int) off.available())
                    {
                        const int k = juce::jmin (av, got.getNumSamples() - pos);
                        if (k <= 0) { std::vector<float> sink ((size_t) av); std::vector<float*> sp ((size_t) nch, sink.data()); off.retrieve (sp.data(), (size_t) av); continue; }
                        for (int c = 0; c < nch; ++c) op[(size_t) c] = got.getWritePointer (c, pos);
                        off.retrieve (op.data(), (size_t) k);
                        pos += k;
                    }
                };
                // feed in the sizes the stretcher asks for, collecting output as it comes
                for (int fed = 0; fed < len;)
                {
                    const int want = juce::jlimit (1, len - fed, (int) std::max ((size_t) 256, off.getSamplesRequired()));
                    for (int c = 0; c < nch; ++c) ip[(size_t) c] = source.getReadPointer (c, s0 + fed);
                    fed += want;
                    off.process (ip.data(), (size_t) want, fed >= len);
                    drain();
                }
                for (int guard = 0; guard < 1000 && off.available() >= 0; ++guard) { drain(); if (off.available() == 0) juce::Thread::sleep (0); }
                for (int c = 0; c < nch; ++c) warped.copyFrom (c, 0, got, c, 0, len);
            }

            // 2. pitch: realtime-mode stretcher driven by the pitch curve, looked up through the time map
            bool anyPitch = false;
            for (auto& n : notes) if (n.pitchEdited() && n.end > is && n.start < ie) anyPitch = true;
            juce::AudioBuffer<float> rendered (warped);
            if (anyPitch)
            {
            RB rb ((size_t) fs, (size_t) nch, RB::OptionProcessRealTime | RB::OptionEngineFiner | RB::OptionFormantPreserved
                                              | RB::OptionPitchHighConsistency | RB::OptionChannelsTogether);
            const int pre = (int) rb.getPreferredStartPad();
            const int delay = (int) rb.getStartDelay();
            rendered.clear();
            int written = -delay;   // output samples to discard first
            std::vector<const float*> inPtr ((size_t) nch);
            std::vector<float*> outPtr ((size_t) nch);
            juce::AudioBuffer<float> zeros (nch, juce::jmax (pre, 4 * hop));
            zeros.clear();
            juce::AudioBuffer<float> got (nch, 16384);

            auto pull = [&]
            {
                for (;;)
                {
                    const int av = (int) rb.available();
                    if (av <= 0) break;
                    const int k = juce::jmin (av, got.getNumSamples());
                    for (int c = 0; c < nch; ++c) outPtr[(size_t) c] = got.getWritePointer (c);
                    rb.retrieve (outPtr.data(), (size_t) k);
                    for (int i = 0; i < k; ++i, ++written)
                        if (written >= 0 && written < rendered.getNumSamples())
                            for (int c = 0; c < nch; ++c) rendered.setSample (c, written, got.getSample (c, i));
                }
            };

            if (pre > 0)
            {
                for (int c = 0; c < nch; ++c) inPtr[(size_t) c] = zeros.getReadPointer (c);
                rb.setPitchScale (1.0);
                rb.process (inPtr.data(), (size_t) pre, false);
                pull();
            }
            // Ratios set now act on audio that entered Rubber Band earlier (its start delay plus
            // most of its analysis window): look the pitch curve up that far back.
            // Measured: a +/-40 cent vibrato cancels to under 2 cents with this lead.
            const double lead = -(delay + 0.7 * pre) / fs - (fs > 60000.0 ? 0.010 : 0.0) + pitchLeadRef();
            for (int p = 0; p < len; p += hop)
            {
                const int blk = juce::jmin (hop, len - p);
                const double tw = is + (p + 0.5 * blk) / fs + lead;      // time in the warped audio
                const int f = a.frameAt (time.inverse (tw));            // where that came from
                const double semis = f < (int) pitch.shift.size() ? pitch.shift[(size_t) f] : 0.0;
                const double form = f < (int) pitch.formant.size() ? pitch.formant[(size_t) f] : 0.0;
                rb.setPitchScale (std::pow (2.0, semis / 12.0));
                rb.setFormantScale (form != 0.0 ? std::pow (2.0, form / 12.0) / std::pow (2.0, semis / 12.0) : 0.0);
                for (int c = 0; c < nch; ++c) inPtr[(size_t) c] = warped.getReadPointer (c, p);
                rb.process (inPtr.data(), (size_t) blk, false);
                pull();
            }
            for (int k = 0; k < 8 && written < rendered.getNumSamples(); ++k)
            {
                for (int c = 0; c < nch; ++c) inPtr[(size_t) c] = zeros.getReadPointer (c);
                rb.process (inPtr.data(), (size_t) zeros.getNumSamples(), k == 7);
                pull();
            }
            }

            // splice in with crossfades at both ends (the pads are unedited, so both sides agree)
            for (int c = 0; c < nch; ++c)
                for (int i = 0; i < len; ++i)
                {
                    float g = 1.0f;
                    if (i < fade) g = (float) i / fade;
                    else if (i >= len - fade) g = (float) (len - 1 - i) / fade;
                    const float orig = source.getSample (c, s0 + i);
                    out.setSample (c, s0 + i, orig + g * (rendered.getSample (c, i) - orig));
                }
        }

        // gains, with 5 ms ramps, applied at the notes' edited positions
        const int ramp = (int) (0.005 * fs);
        for (auto& n : notes)
        {
            if (std::abs (n.gainDb) < 1e-6) continue;
            const float g = juce::Decibels::decibelsToGain ((float) n.gainDb);
            const int a0 = juce::jmax (0, (int) (time.map (n.start) * fs)), a1 = juce::jmin (total, (int) (time.map (n.end) * fs));
            for (int i = a0; i < a1; ++i)
            {
                float w = 1.0f;
                if (i - a0 < ramp) w = (float) (i - a0) / ramp;
                if (a1 - 1 - i < ramp) w = juce::jmin (w, (float) (a1 - 1 - i) / ramp);
                const float k = 1.0f + (g - 1.0f) * w;
                for (int c = 0; c < nch; ++c) out.setSample (c, i, out.getSample (c, i) * k);
            }
        }
        return out;
    }

    struct Reference { juce::String name; juce::File file; juce::AudioBuffer<float> audio; double rate = 48000, lufs = 0; };

    /** Reads a file to stereo at `rate` and measures it. Null if it cannot be read or is empty. */
    inline std::shared_ptr<Reference> loadReference (const juce::File& f, juce::AudioFormatManager& formats, double rate, juce::String* error = nullptr)
    {
        std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
        if (r == nullptr || r->lengthInSamples <= 0) { if (error) *error = "Cannot read " + f.getFileName(); return {}; }
        if (r->lengthInSamples > (juce::int64) (r->sampleRate * 60 * 30)) { if (error) *error = f.getFileName() + " is longer than 30 minutes"; return {}; }
        juce::AudioBuffer<float> src (2, (int) r->lengthInSamples);
        r->read (&src, 0, (int) r->lengthInSamples, 0, true, true);             // mono plays on both sides
        auto t = std::make_shared<Reference>();
        t->name = f.getFileNameWithoutExtension();
        t->file = f;
        t->rate = rate;
        if (std::abs (r->sampleRate - rate) < 0.5) t->audio = std::move (src);
        else
        {
            const double ratio = r->sampleRate / rate;
            const int out = (int) std::ceil (src.getNumSamples() / ratio);
            t->audio.setSize (2, out);
            for (int ch = 0; ch < 2; ++ch)
            {
                juce::WindowedSincInterpolator interp;
                interp.process (ratio, src.getReadPointer (ch), t->audio.getWritePointer (ch), out, src.getNumSamples(), 0);
            }
        }
        t->lufs = tonkori::loudness::analyse (t->audio, rate).integrated;
        return t;
    }

    /** The mix as the MXF export held it. */
    inline juce::AudioBuffer<float> mxfMix (juce::AudioFormatReader* r)
    {
            juce::AudioBuffer<float> mix;
            juce::AudioBuffer<float> in ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&in, 0, (int) r->lengthInSamples, 0, true, true);
            if (std::abs (r->sampleRate - 48000.0) < 0.5) mix = std::move (in);
            else
            {
                // MXF carries 48 kHz: the mix resampled (windowed sinc)
                const double ratio = r->sampleRate / 48000.0;
                const int outLen = (int) std::ceil (in.getNumSamples() / ratio);
                mix.setSize (in.getNumChannels(), outLen);
                for (int c = 0; c < in.getNumChannels(); ++c)
                {
                    juce::WindowedSincInterpolator interp;
                    std::vector<float> padded ((size_t) in.getNumSamples() + 256, 0.0f);
                    std::copy (in.getReadPointer (c), in.getReadPointer (c) + in.getNumSamples(), padded.begin());
                    interp.process (ratio, padded.data(), mix.getWritePointer (c), outLen);
                }
            }
            return mix;
    }

    /** A track's clips as placed, summed. */
    inline juce::AudioBuffer<float> trackAudio (te::AudioTrack& t, int channels, double rate, juce::int64 frames, juce::StringArray& remarks)
    {
        juce::AudioBuffer<float> out (std::max (1, channels), (int) frames);
        out.clear();
        auto& fm = t.edit.engine.getAudioFileFormatManager().readFormatManager;
        for (auto* c : t.getClips())
        {
            auto* ac = dynamic_cast<te::AudioClipBase*> (c);
            if (ac == nullptr || ac->isMuted()) continue;
            const auto file = ac->getAudioFile().getFile();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
            if (reader == nullptr) { remarks.add (t.getName() + ": " + file.getFileName() + " cannot be read"); continue; }
            if (std::abs (ac->getSpeedRatio() - 1.0) > 1e-9 || ac->getAutoTempo() || ac->getWarpTime() || ac->getIsReversed() || ac->isLooping())
                remarks.add (t.getName() + ": " + ac->getName() + " plays stretched, looped or reversed; its audio is written as recorded");
            const auto pos = ac->getPosition();
            const double start = pos.getStart().inSeconds(), end = pos.getEnd().inSeconds(), offset = pos.getOffset().inSeconds();
            const double gain = juce::Decibels::decibelsToGain ((double) ac->getGainDB());
            const auto fin = tonkori::fades::effective (*ac, true), fout = tonkori::fades::effective (*ac, false);
            const double ratio = reader->sampleRate / rate;
            const auto first = (juce::int64) std::llround (start * rate), last = std::min (frames, (juce::int64) std::llround (end * rate));
            if (last <= first) continue;
            const auto n = (int) (last - first);
            const auto srcStart = (juce::int64) std::llround (offset * reader->sampleRate);
            const int srcLen = (int) std::ceil (n * ratio) + 4;
            juce::AudioBuffer<float> src ((int) reader->numChannels, srcLen);
            src.clear();
            reader->read (&src, 0, srcLen, srcStart, true, true);
            juce::AudioBuffer<float> at ((int) reader->numChannels, n);
            if (std::abs (ratio - 1.0) < 1e-12) for (int ch = 0; ch < at.getNumChannels(); ++ch) at.copyFrom (ch, 0, src, ch, 0, n);
            else
                for (int ch = 0; ch < at.getNumChannels(); ++ch)
                {
                    juce::LagrangeInterpolator li;
                    li.process (ratio, src.getReadPointer (ch), at.getWritePointer (ch), n, srcLen, 0);
                }
            for (int i = 0; i < n; ++i)
            {
                const double tc = (double) i / rate, left = (double) (n - i) / rate;
                double g = gain;
                if (fin.first.inSeconds() > 0 && tc < fin.first.inSeconds()) g *= fin.second.gainAt (tc / fin.first.inSeconds());
                if (fout.first.inSeconds() > 0 && left < fout.first.inSeconds()) g *= fout.second.gainAt (left / fout.first.inSeconds());
                for (int ch = 0; ch < out.getNumChannels(); ++ch)
                {
                    float v;
                    if (at.getNumChannels() == out.getNumChannels()) v = at.getSample (ch, i);
                    else if (out.getNumChannels() == 1) { v = 0; for (int s = 0; s < at.getNumChannels(); ++s) v += at.getSample (s, i); v /= (float) at.getNumChannels(); }
                    else v = ch < at.getNumChannels() ? at.getSample (ch, i) : 0.0f;
                    out.addSample (ch, (int) first + i, (float) (v * g));
                }
            }
        }
        return out;
    }

}

namespace build81::bformat
{
    namespace ambi = tonkori::immersive::ambi;
    struct File
    {
        juce::AudioBuffer<float> audio;     // ACN order, SN3D
        double sampleRate = 0;
        int order = 0;
        juce::String source;                // "ambiX", "FuMa" or "N3D"
        std::vector<int> components;        // the ACN channels the file holds (a full order: all of them), in the file's order
    };

    namespace detail
    {
        inline const juce::uint8* bformatGuidTail()
        {
            static const juce::uint8 tail[8] { 0x86, 0x44, 0xC8, 0xC1, 0xCA, 0x00, 0x00, 0x00 };
            return tail;
        }
        inline const juce::uint8* waveGuidTail()     // KSDATAFORMAT_SUBTYPE_PCM / IEEE_FLOAT
        {
            static const juce::uint8 tail[8] { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 };
            return tail;
        }

        /** The most audio a RIFF file holds before Tonkori writes RF64 instead (a test lowers it). */
        inline juce::uint64& riffLimit()
        {
            static juce::uint64 limit = 0xFFFFFF00ull - 80;
            return limit;
        }
    }

    /** Writes a WAV (`bformat`: the .amb B-format GUID; else the ordinary PCM or float GUID), 16, 24 or 32-bit
        (32 is float). Tonkori's own small writer: RIFF, or RF64 past the RIFF limit. */
    inline bool writeWavRaw (const juce::File& f, const juce::AudioBuffer<float>& b, double sampleRate, int bits, bool bformat, juce::String& error)
    {
        const int ch = b.getNumChannels(), n = b.getNumSamples();
        if (bits != 16 && bits != 24 && bits != 32) { error = "unsupported bit depth"; return false; }
        const juce::uint64 dataBytes = (juce::uint64) ch * (juce::uint64) n * (juce::uint64) (bits / 8);
        const bool rf64 = dataBytes > detail::riffLimit();
        f.deleteFile();
        auto out = f.createOutputStream();
        if (out == nullptr) { error = "cannot write " + f.getFullPathName(); return false; }
        const bool isFloat = bits == 32;
        const juce::uint64 riffSize = 4 + (rf64 ? 8 + 28 : 0) + 8 + 40 + 8 + dataBytes + (dataBytes & 1);
        out->write (rf64 ? "RF64" : "RIFF", 4);
        out->writeInt (rf64 ? -1 : (int) riffSize);
        out->write ("WAVE", 4);
        if (rf64)
        {
            // EBU Tech 3306: the 64-bit sizes, first after WAVE; the RIFF and data sizes above and below read 0xFFFFFFFF
            out->write ("ds64", 4);
            out->writeInt (28);
            out->writeInt64 ((juce::int64) riffSize);
            out->writeInt64 ((juce::int64) dataBytes);
            out->writeInt64 ((juce::int64) n);
            out->writeInt (0);                                       // no table
        }
        out->write ("fmt ", 4);
        out->writeInt (40);
        out->writeShort ((short) (juce::uint16) 0xFFFE);
        out->writeShort ((short) ch);
        out->writeInt ((int) sampleRate);
        out->writeInt ((int) (sampleRate * ch * (bits / 8)));
        out->writeShort ((short) (ch * (bits / 8)));
        out->writeShort ((short) bits);
        out->writeShort (22);
        out->writeShort ((short) bits);
        out->writeInt (0);                                           // channel mask: none
        out->writeInt (isFloat ? 3 : 1);                             // the GUID's first field
        if (bformat) { out->writeShort (0x0721); out->writeShort (0x11D3); out->write (detail::bformatGuidTail(), 8); }
        else         { out->writeShort (0x0000); out->writeShort (0x0010); out->write (detail::waveGuidTail(), 8); }
        out->write ("data", 4);
        out->writeInt (rf64 ? -1 : (int) dataBytes);
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < ch; ++c)
            {
                const float v = b.getSample (c, i);
                if (isFloat) { out->writeFloat (v); continue; }
                const double full = bits == 16 ? 32767.0 : 8388607.0;
                const int s = (int) std::lrint (std::clamp ((double) v, -1.0, 1.0) * full);
                out->writeByte ((char) (s & 0xff));
                out->writeByte ((char) ((s >> 8) & 0xff));
                if (bits == 24) out->writeByte ((char) ((s >> 16) & 0xff));
            }
        if ((dataBytes & 1) != 0) out->writeByte (0);
        out->flush();
        if (out->getStatus().failed()) { error = out->getStatus().getErrorMessage(); return false; }
        return true;
    }

    /** Reads a WAV (RIFF, or RF64 / BW64 past 4 GB) of 16, 24 or 32-bit integer or 32 or 64-bit float samples, any GUID;
        says whether it is B-format. */
    inline bool readWavRaw (const juce::File& f, juce::AudioBuffer<float>& b, double& sampleRate, bool& bformat, juce::String& error, bool headerOnly = false)
    {
        juce::FileInputStream in (f);
        if (! in.openedOk()) { error = "cannot open " + f.getFileName(); return false; }
        char id[4];
        if (in.read (id, 4) != 4 || (std::memcmp (id, "RIFF", 4) != 0 && std::memcmp (id, "RF64", 4) != 0 && std::memcmp (id, "BW64", 4) != 0))
        { error = f.getFileName() + " is not a RIFF WAV file"; return false; }
        in.readInt();
        if (in.read (id, 4) != 4 || std::memcmp (id, "WAVE", 4) != 0) { error = f.getFileName() + " is not a WAV file"; return false; }
        int channels = 0, bits = 0, format = 0;
        juce::int64 dataSize64 = -1;                                  // from ds64, for a data chunk whose 32-bit size is 0xFFFFFFFF
        bformat = false;
        while (! in.isExhausted())
        {
            if (in.read (id, 4) != 4) break;
            juce::int64 size = (juce::uint32) in.readInt();
            if (std::memcmp (id, "data", 4) == 0 && size == 0xFFFFFFFFll && dataSize64 >= 0) size = dataSize64;
            const juce::int64 next = in.getPosition() + size + (size & 1);
            if (std::memcmp (id, "ds64", 4) == 0 && size >= 24)
            {
                in.readInt64();                                       // the RIFF size
                dataSize64 = in.readInt64();
            }
            else if (std::memcmp (id, "fmt ", 4) == 0)
            {
                format = (juce::uint16) in.readShort();
                channels = (juce::uint16) in.readShort();
                sampleRate = (double) (juce::uint32) in.readInt();
                in.readInt(); in.readShort();
                bits = (juce::uint16) in.readShort();
                if (format == 0xFFFE && size >= 40)
                {
                    in.readShort(); in.readShort(); in.readInt();
                    const juce::uint32 d1 = (juce::uint32) in.readInt();
                    const juce::uint16 d2 = (juce::uint16) in.readShort(), d3 = (juce::uint16) in.readShort();
                    juce::uint8 d4[8];
                    in.read (d4, 8);
                    bformat = d2 == 0x0721 && d3 == 0x11D3 && std::memcmp (d4, detail::bformatGuidTail(), 8) == 0;
                    format = (int) d1;
                }
            }
            else if (std::memcmp (id, "data", 4) == 0)
            {
                if (channels <= 0 || bits <= 0) { error = f.getFileName() + ": no format before the audio"; return false; }
                if (headerOnly) { b.setSize (channels, 0); return true; }
                const int bytes = bits / 8;
                const bool isFloat = format == 3;
                if (! ((isFloat && (bits == 32 || bits == 64)) || (format == 1 && (bits == 16 || bits == 24 || bits == 32))))
                { error = f.getFileName() + ": unsupported sample format"; return false; }
                const int frames = (int) std::min<juce::int64> (size / (bytes * channels), std::numeric_limits<int>::max());
                b.setSize (channels, frames);
                juce::HeapBlock<juce::uint8> frame ((size_t) (bytes * channels));
                for (int i = 0; i < frames; ++i)
                {
                    if (in.read (frame.get(), bytes * channels) != bytes * channels) { error = f.getFileName() + " ends early"; return false; }
                    const juce::uint8* p = frame.get();
                    for (int c = 0; c < channels; ++c, p += bytes)
                    {
                        float v = 0;
                        if (isFloat && bits == 32) { const juce::uint32 u = juce::ByteOrder::littleEndianInt (p); std::memcpy (&v, &u, 4); }
                        else if (isFloat) { const juce::uint64 u = juce::ByteOrder::littleEndianInt64 (p); double d; std::memcpy (&d, &u, 8); v = (float) d; }
                        else if (bits == 16) v = (float) (juce::int16) juce::ByteOrder::littleEndianShort (p) / 32768.0f;
                        else if (bits == 24) v = (float) juce::ByteOrder::littleEndian24Bit (p) / 8388608.0f;
                        else v = (float) ((double) (juce::int32) juce::ByteOrder::littleEndianInt (p) / 2147483648.0);
                        b.setSample (c, i, v);
                    }
                }
                return true;
            }
            in.setPosition (next);
        }
        error = f.getFileName() + " has no audio";
        return false;
    }

    /** Writes ambiX (ACN, SN3D, tagged), `bits` 16, 24 or 32 (float). */
    inline bool writeAmbiX (const juce::File& f, const juce::AudioBuffer<float>& acn, double sampleRate, int bits, juce::String& error)
    {
        if (ambi::orderForChannels (acn.getNumChannels()) < 1) { error = juce::String (acn.getNumChannels()) + " channels are no full ambisonic order"; return false; }
        juce::WavAudioFormat wav;
        f.deleteFile();
        std::unique_ptr<juce::OutputStream> stream (f.createOutputStream());
        if (stream == nullptr) { error = "cannot write " + f.getFullPathName(); return false; }
        auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate).withNumChannels (acn.getNumChannels()).withBitsPerSample (bits)
                        .withMetadataValues ({ { juce::WavAudioFormat::aswgAmbisonicFormat, "ambiX" }, { juce::WavAudioFormat::aswgAmbisonicChnOrder, "ACN" },
                                               { juce::WavAudioFormat::aswgAmbisonicNorm, "SN3D" } });
        if (bits == 32) opts = opts.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        auto w = wav.createWriterFor (stream, opts);
        if (w == nullptr) { error = "cannot write " + f.getFullPathName(); return false; }
        if (! w->writeFromAudioSampleBuffer (acn, 0, acn.getNumSamples())) { error = "writing " + f.getFileName() + " failed"; return false; }
        return true;
    }

    /** Writes FuMa .amb (float samples, B-format GUID) from ambiX of order 1 to 3: every component, or only those in
        `components` when it is one of the .amb mixed-order sets (ambi::fumaMixedSet). */
    inline bool writeFuMa (const juce::File& f, const juce::AudioBuffer<float>& acn, double sampleRate, juce::String& error, const std::vector<int>& components = {})
    {
        const int order = ambi::orderForChannels (acn.getNumChannels());
        if (order < 1 || order > 3) { error = "FuMa holds orders 1 to 3 only"; return false; }
        if (components.empty())
        {
            juce::AudioBuffer<float> fuma (acn);
            ambi::ambixToFuma (fuma);
            return writeWavRaw (f, fuma, sampleRate, 32, true, error);
        }
        const int count = (int) components.size();
        if (ambi::fumaMixedSet (count) != components) { error = "these components are not one of the .amb sets (3, 4, 5, 6, 7, 8, 9, 11 or 16 channels)"; return false; }
        juce::AudioBuffer<float> fuma (count, acn.getNumSamples());
        for (int i = 0; i < count; ++i)
        {
            const int a = components[(size_t) i];
            if (a >= acn.getNumChannels()) { error = "component " + juce::String (a) + " is beyond the audio's order"; return false; }
            int n, m;
            ambi::acnToDegree (a, n, m);
            fuma.copyFrom (i, 0, acn, a, 0, acn.getNumSamples());
            fuma.applyGain (i, 0, acn.getNumSamples(), (float) ambi::fumaWeight (n, std::abs (m)));
        }
        return writeWavRaw (f, fuma, sampleRate, 32, true, error);
    }

    /** Reads any B-format file into ambiX; false with a reason when it is not one Tonkori can read. */
    inline bool read (const juce::File& f, File& out, juce::String& error)
    {
        error.clear();
        juce::AudioBuffer<float> raw;
        double rate = 0;
        bool bformat = false;
        juce::String source = "ambiX";
        juce::String rawError;
        juce::AudioBuffer<float> header;
        if (f.hasFileExtension ("wav;amb") && readWavRaw (f, header, rate, bformat, rawError, true) && bformat)
        {
            if (! readWavRaw (f, raw, rate, bformat, error)) return false;
            source = "FuMa";
        }
        else
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
            if (r == nullptr) { error = rawError.isNotEmpty() ? rawError : f.getFileName() + " is not an audio file Tonkori reads"; return false; }
            if (r->lengthInSamples > std::numeric_limits<int>::max()) { error = f.getFileName() + " is too long"; return false; }
            raw.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&raw, 0, (int) r->lengthInSamples, 0, true, true);
            rate = r->sampleRate;
            const auto fmt = r->metadataValues[juce::WavAudioFormat::aswgAmbisonicFormat].toLowerCase();
            const auto order = r->metadataValues[juce::WavAudioFormat::aswgAmbisonicChnOrder].toLowerCase();
            const auto norm = r->metadataValues[juce::WavAudioFormat::aswgAmbisonicNorm].toLowerCase();
            if (fmt.contains ("fuma") || order.contains ("fuma") || norm.contains ("fuma") || norm.contains ("maxn")) source = "FuMa";
            else if (norm.contains ("n3d") && ! norm.contains ("sn3d")) source = "N3D";
        }
        const int fileChannels = raw.getNumChannels();
        if (source == "FuMa" && ambi::orderForChannels (fileChannels) < 1 && ! ambi::fumaMixedSet (fileChannels).empty())
        {
            // a mixed-order .amb: each of its channels to its ACN place, FuMa's weight undone; the rest silent
            const auto set = ambi::fumaMixedSet (fileChannels);
            int top = 0;
            for (int a : set) { int n, m; ambi::acnToDegree (a, n, m); top = std::max (top, n); }
            juce::AudioBuffer<float> acn (ambi::channelsForOrder (top), raw.getNumSamples());
            acn.clear();
            for (int i = 0; i < fileChannels; ++i)
            {
                const int a = set[(size_t) i];
                int n, m;
                ambi::acnToDegree (a, n, m);
                acn.copyFrom (a, 0, raw, i, 0, raw.getNumSamples());
                acn.applyGain (a, 0, raw.getNumSamples(), (float) (1.0 / ambi::fumaWeight (n, std::abs (m))));
            }
            out.audio = std::move (acn);
            out.sampleRate = rate;
            out.order = top;
            out.source = source;
            out.components = set;
            return true;
        }
        const int order = ambi::orderForChannels (fileChannels);
        if (order < 1 || order > ambi::maxOrder)
        {
            error = f.getFileName() + " has " + juce::String (fileChannels) + " channels: B-format needs 4, 9 or 16 (first to third order, full sphere), "
                    "or one of FuMa's mixed-order sets in an .amb (3, 5, 6, 7, 8 or 11)";
            return false;
        }
        out.components = source == "FuMa" ? ambi::fumaMixedSet (fileChannels) : ambi::fullSet (order);
        if (source == "FuMa") ambi::fumaToAmbix (raw);
        else if (source == "N3D")
            for (int c = 0; c < raw.getNumChannels(); ++c)
            {
                int n, m;
                ambi::acnToDegree (c, n, m);
                raw.applyGain (c, 0, raw.getNumSamples(), (float) (1.0 / std::sqrt (2.0 * n + 1.0)));
            }
        out.audio = std::move (raw);
        out.sampleRate = rate;
        out.order = order;
        out.source = source;
        return true;
    }
}

namespace build81::bw64
{
    using tonkori::immersive::bw64::ChnaEntry;
    namespace detail = tonkori::immersive::bw64::detail;
    /** Writes the channels of `audio` as BW64 with ds64; chna and axml when given. 16, 24 or 32-bit PCM, or 32-bit float. */
    inline bool write (const juce::File& f, const juce::AudioBuffer<float>& audio, double rate, int bits, bool asFloat,
                       const juce::String& axml, const std::vector<ChnaEntry>& chna, juce::String& error)
    {
        using namespace detail;
        if (bits != 16 && bits != 24 && bits != 32) { error = "BW64 is written at 16, 24 or 32 bits"; return false; }
        asFloat = asFloat && bits == 32;
        const int channels = std::max (1, audio.getNumChannels());
        const juce::int64 frames = audio.getNumSamples();
        const int bytes = bits / 8;
        const juce::uint64 dataSize = (juce::uint64) frames * (juce::uint64) (channels * bytes);
        const juce::uint32 chnaSize = chna.empty() ? 0u : (juce::uint32) (4 + 40 * chna.size());
        const auto axmlSize = (juce::uint32) axml.getNumBytesAsUTF8();
        auto padded = [] (juce::uint64 n) { return n + (n & 1); };
        const juce::uint64 riffSize = 4 + (8 + 28) + (8 + 16) + (chnaSize > 0 ? 8 + padded (chnaSize) : 0) + (axmlSize > 0 ? 8 + padded (axmlSize) : 0)
                                      + 8 + padded (dataSize);

        f.deleteFile();
        juce::FileOutputStream o (f);
        if (! o.openedOk()) { error = "the file cannot be written"; return false; }
        id (o, "BW64"); u32 (o, 0xffffffffu); id (o, "WAVE");
        id (o, "ds64"); u32 (o, 28); u64 (o, riffSize); u64 (o, dataSize); u64 (o, (juce::uint64) frames); u32 (o, 0);
        id (o, "fmt "); u32 (o, 16);
        u16 (o, asFloat ? 3 : 1); u16 (o, channels); u32 (o, (juce::uint32) std::llround (rate));
        u32 (o, (juce::uint32) std::llround (rate) * (juce::uint32) (channels * bytes)); u16 (o, channels * bytes); u16 (o, bits);
        if (chnaSize > 0)
        {
            id (o, "chna"); u32 (o, chnaSize);
            std::vector<int> tracks;
            for (auto& e : chna) if (std::find (tracks.begin(), tracks.end(), e.track) == tracks.end()) tracks.push_back (e.track);
            u16 (o, (int) tracks.size()); u16 (o, (int) chna.size());
            for (auto& e : chna)
            {
                u16 (o, e.track);
                fixed (o, e.uid, 12); fixed (o, e.trackRef, 14); fixed (o, e.packRef, 11);
                o.writeByte (0);
            }
        }
        if (axmlSize > 0)
        {
            id (o, "axml"); u32 (o, axmlSize);
            o.write (axml.toRawUTF8(), axmlSize);
            if (axmlSize & 1) o.writeByte (0);
        }
        id (o, "data"); u32 (o, 0xffffffffu);
        std::vector<char> row ((size_t) (channels * bytes));
        for (juce::int64 i = 0; i < frames; ++i)
        {
            char* p = row.data();
            for (int c = 0; c < channels; ++c)
            {
                const float x = c < audio.getNumChannels() ? audio.getSample (c, (int) i) : 0.0f;
                if (asFloat) { float v = x; std::memcpy (p, &v, 4); p += 4; continue; }          // little-endian hosts (Apple silicon, x86)
                const double scale = bits == 16 ? 32768.0 : bits == 24 ? 8388608.0 : 2147483648.0;
                const auto v = (juce::int64) juce::jlimit (-scale, scale - 1.0, std::round ((double) x * scale));
                for (int b = 0; b < bytes; ++b) *p++ = (char) ((v >> (8 * b)) & 0xff);
            }
            o.write (row.data(), row.size());
        }
        if (dataSize & 1) o.writeByte (0);
        o.flush();
        if (o.getStatus().failed()) { error = "the file cannot be written: " + o.getStatus().getErrorMessage(); return false; }
        return true;
    }
}

namespace build81::poly
{
    namespace a2m = tonkori::a2m;
    using tonkori::notes::midiToHz;
    constexpr int fftOrder = 12, fftSize = 1 << fftOrder, hopSize = fftSize / 8, bins = fftSize / 2 + 1, maxHarm = 24;

    struct PolyNote
    {
        double start = 0, end = 0;       // seconds
        int pitch = 60;
        int velocity = 100;
        int layer = 0;                   // which stem it came from (0 when there are none)
        // analysis: per frame from firstFrame, the fundamental (Hz) and each harmonic's peak magnitude
        int firstFrame = 0;
        std::vector<float> f0;
        std::vector<std::array<float, maxHarm>> amp;
        // edits
        double shift = 0.0;              // semitones
        float gainDb = 0.0f;
        std::array<float, maxHarm> harmDb {};
        bool muted = false;

        bool edited() const
        {
            if (muted || std::abs (shift) > 1.0e-6 || std::abs (gainDb) > 1.0e-4f) return true;
            for (auto h : harmDb) if (std::abs (h) > 1.0e-4f) return true;
            return false;
        }
        int lastFrame() const { return firstFrame + (int) f0.size() - 1; }
        double meanLevelDb() const
        {
            double e = 0;
            for (auto& a : amp) for (auto v : a) e += (double) v * v;
            return amp.empty() ? -120.0 : 10.0 * std::log10 (e / (double) amp.size() + 1.0e-20);
        }
    };

    struct Analysis
    {
        double fs = 48000.0;
        int frames = 0;
        std::vector<PolyNote> notes;
        /** The time of frame f's window centre, and the (fractional) frame whose centre is at t. */
        double frameTime (int f) const;
        double frameAt (double t) const;
    };

    //==============================================================================
    inline const std::vector<float>& hann()
    {
        static const std::vector<float> w = []
        {
            std::vector<float> v ((size_t) fftSize);
            for (int i = 0; i < fftSize; ++i) v[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) fftSize);
            return v;
        }();
        return w;
    }

    /** Complex spectra of one channel: frames x bins, interleaved re/im (JUCE's real-only layout). */
    struct Spectra
    {
        int frames = 0;
        std::vector<float> data;    // frames * fftSize * 2
        float* frame (int f)             { return data.data() + (size_t) f * fftSize * 2; }
        const float* frame (int f) const { return data.data() + (size_t) f * fftSize * 2; }
    };

    inline int numFrames (juce::int64 n) { return n <= 0 ? 0 : (int) ((n + hopSize - 1) / hopSize) + fftSize / hopSize; }

    /** Frame f covers samples [f * hop - fftSize + hop, ...): frames start before the audio so every sample is
        covered by the full overlap (perfect reconstruction to the first sample). */
    inline juce::int64 frameStart (int f) { return (juce::int64) f * hopSize - (fftSize - hopSize); }

    inline double Analysis::frameTime (int f) const { return ((double) frameStart (f) + fftSize * 0.5) / fs; }
    inline double Analysis::frameAt (double t) const { return (t * fs - fftSize * 0.5 + (fftSize - hopSize)) / hopSize; }

    inline Spectra forward (const float* x, juce::int64 n)
    {
        Spectra s;
        s.frames = numFrames (n);
        s.data.assign ((size_t) s.frames * fftSize * 2, 0.0f);
        juce::dsp::FFT fft (fftOrder);
        const auto& w = hann();
        for (int f = 0; f < s.frames; ++f)
        {
            float* b = s.frame (f);
            const auto s0 = frameStart (f);
            for (int i = 0; i < fftSize; ++i)
                if (const auto k = s0 + i; k >= 0 && k < n) b[i] = x[k] * w[(size_t) i];
            fft.performRealOnlyForwardTransform (b, true);
        }
        return s;
    }

    /** Weighted overlap-add (analysis and synthesis Hann, divided by the summed squared window). */
    inline void inverseAdd (const Spectra& s, float* out, juce::int64 n, const std::vector<char>& onlyFrames)
    {
        juce::dsp::FFT fft (fftOrder);
        const auto& w = hann();
        // the overlapped squared windows add up to a constant (the hop divides the window): their sum over a hop
        static const float norm = []
        {
            double sum = 0;
            for (auto v : hann()) sum += (double) v * v;
            return (float) (sum / hopSize);
        }();
        std::vector<float> b ((size_t) fftSize * 2);
        for (int f = 0; f < s.frames; ++f)
        {
            if (! onlyFrames.empty() && ! onlyFrames[(size_t) f]) continue;
            std::copy (s.frame (f), s.frame (f) + fftSize * 2, b.begin());
            fft.performRealOnlyInverseTransform (b.data());
            const auto s0 = frameStart (f);
            for (int i = 0; i < fftSize; ++i)
                if (const auto k = s0 + i; k >= 0 && k < n) out[k] += b[(size_t) i] * w[(size_t) i] / norm;
        }
    }

    inline float magAt (const float* fr, int k)       { return std::hypot (fr[2 * k], fr[2 * k + 1]); }

    /** The magnitude of a sinusoid near fractional bin `pos`: the highest of the bins around it, refined by
        parabolic interpolation in dB. Returns the peak magnitude and writes its fractional bin. */
    inline float peakNear (const float* fr, double pos, double* where = nullptr)
    {
        const int k0 = juce::jlimit (1, bins - 2, (int) std::floor (pos - 1.0)), k1 = juce::jlimit (1, bins - 2, (int) std::ceil (pos + 1.0));
        int best = k0; float bm = 0;
        for (int k = k0; k <= k1; ++k) if (const float m = magAt (fr, k); m > bm) { bm = m; best = k; }
        const double a = 20.0 * std::log10 (magAt (fr, best - 1) + 1e-12), b = 20.0 * std::log10 (bm + 1e-12), c = 20.0 * std::log10 (magAt (fr, best + 1) + 1e-12);
        const double den = a - 2.0 * b + c;
        const double d = std::abs (den) > 1e-9 ? juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / den) : 0.0;
        if (where) *where = best + d;
        return (float) std::pow (10.0, (b - 0.25 * (a - c) * d) / 20.0);
    }

    /** The Hann window's main lobe, relative: 1 at the centre, 0.5 one bin away, 0 at two. */
    inline float lobe (double d)
    {
        d = std::abs (d);
        if (d < 1.0e-6) return 1.0f;
        if (d >= 2.0) return 0.0f;
        const double pd = juce::MathConstants<double>::pi * d;
        if (std::abs (d - 1.0) < 1.0e-6) return 0.5f;
        return (float) std::abs (std::sin (pd) / (pd * (1.0 - d * d)));
    }

    //==============================================================================
    /** Finds the notes in mono audio and measures each one's fundamental and harmonics per frame. */
    inline Analysis analyse (const float* x, juce::int64 n, double fs, int maxVoices = 6)
    {
        Analysis a;
        a.fs = fs;
        const auto events = a2m::harmony (x, n, fs, maxVoices);
        const auto S = forward (x, n);
        a.frames = S.frames;
        const double binHz = fs / fftSize;
        for (auto& e : events)
        {
            PolyNote note;
            note.start = e.start; note.end = e.end; note.pitch = e.pitch; note.velocity = e.velocity;
            // frames whose window centre is inside the note
            const int f0 = juce::jmax (0, (int) std::ceil (a.frameAt (note.start)));
            const int f1 = juce::jmin (S.frames - 1, (int) std::floor (a.frameAt (note.end)));
            if (f1 < f0) continue;
            note.firstFrame = f0;
            for (int f = f0; f <= f1; ++f)
            {
                const float* fr = S.frame (f);
                // the fundamental, within half a semitone of the note: the frequency whose harmonics are strongest
                const double nominal = midiToHz (note.pitch);
                double bestF = nominal, bestS = -1;
                for (int c = -50; c <= 50; c += 4)
                {
                    const double f0hz = nominal * std::pow (2.0, c / 1200.0);
                    double sc = 0;
                    for (int h = 1; h <= 8; ++h)
                    {
                        const double pos = h * f0hz / binHz;
                        if (pos >= bins - 3) break;
                        const int k = (int) std::lround (pos);
                        sc += magAt (fr, k) / std::sqrt ((double) h);
                    }
                    if (sc > bestS) { bestS = sc; bestF = f0hz; }
                }
                // refine on the strongest of the first harmonics
                double where = 0;
                peakNear (fr, bestF / binHz, &where);
                if (std::abs (where * binHz / bestF - 1.0) < 0.03) bestF = where * binHz;
                std::array<float, maxHarm> amps {};
                for (int h = 1; h <= maxHarm; ++h)
                {
                    const double pos = h * bestF / binHz;
                    if (pos >= bins - 3) break;
                    amps[(size_t) h - 1] = peakNear (fr, pos);
                }
                note.f0.push_back ((float) bestF);
                note.amp.push_back (amps);
            }
            // the fundamental smoothed (a 5-frame median): steady where it should be, vibrato kept
            if (note.f0.size() >= 5)
            {
                auto raw = note.f0;
                for (size_t i = 2; i + 2 < raw.size(); ++i)
                {
                    std::array<float, 5> v { raw[i - 2], raw[i - 1], raw[i], raw[i + 1], raw[i + 2] };
                    std::nth_element (v.begin(), v.begin() + 2, v.end());
                    note.f0[i] = v[2];
                }
            }
            if (! note.f0.empty()) a.notes.push_back (std::move (note));
        }
        std::sort (a.notes.begin(), a.notes.end(), [] (auto& p, auto& q) { return p.start != q.start ? p.start < q.start : p.pitch < q.pitch; });
        return a;
    }

    /** What a note expects at bin k in frame f (its harmonics through the window's lobe), with which harmonic
        it is mostly. */
    inline float expected (const PolyNote& n, int f, int k, double binHz, int* harmonic = nullptr)
    {
        const int i = f - n.firstFrame;
        if (i < 0 || i >= (int) n.f0.size()) return 0.0f;
        const double f0 = n.f0[(size_t) i];
        const double h0 = k * binHz / f0;
        float total = 0, best = 0;
        for (int h = juce::jmax (1, (int) std::floor (h0 - 1.0)); h <= juce::jmin (maxHarm, (int) std::ceil (h0 + 1.0)); ++h)
        {
            const float e = n.amp[(size_t) i][(size_t) h - 1] * lobe (k - h * f0 / binHz);
            total += e;
            if (e > best) { best = e; if (harmonic) *harmonic = h; }
        }
        return total;
    }

    /** The note's spectral envelope at a frequency: its harmonics' levels in that frame, interpolated in dB. */
    inline float envelopeAt (const PolyNote& n, int i, double hz)
    {
        const double f0 = n.f0[(size_t) i];
        const double h = hz / f0;
        if (h <= 1.0) return n.amp[(size_t) i][0];
        const int lo = juce::jmin (maxHarm, (int) std::floor (h)), hi = juce::jmin (maxHarm, lo + 1);
        const double t = juce::jlimit (0.0, 1.0, h - lo);
        const double a = 20.0 * std::log10 (n.amp[(size_t) i][(size_t) lo - 1] + 1e-9), b = 20.0 * std::log10 (n.amp[(size_t) i][(size_t) hi - 1] + 1e-9);
        return (float) std::pow (10.0, (a + (b - a) * t) / 20.0);
    }

    //==============================================================================
    /** Renders the edits into `channels` (in place): each channel gets the difference the edited notes make.
        Unedited audio is left bit for bit. The analysis comes from the channels' mono mix. */
    inline void render (juce::AudioBuffer<float>& audio, const Analysis& a)
    {
        std::vector<const PolyNote*> edited;
        for (auto& n : a.notes) if (n.edited()) edited.push_back (&n);
        if (edited.empty()) return;
        const auto len = (juce::int64) audio.getNumSamples();
        const double fs = a.fs, binHz = fs / fftSize;
        const int chans = audio.getNumChannels();

        // the frames where an edited note sounds
        const int frames = numFrames (len);
        std::vector<char> active ((size_t) frames, 0);
        for (auto* n : edited)
            for (int f = n->firstFrame; f <= n->lastFrame() && f < frames; ++f) if (f >= 0) active[(size_t) f] = 1;

        // per channel: the difference spectra (masked share, scaled or taken out), then back to time
        for (int ch = 0; ch < chans; ++ch)
        {
            auto S = forward (audio.getReadPointer (ch), len);
            Spectra D;
            D.frames = S.frames;
            D.data.assign (S.data.size(), 0.0f);
            std::vector<const PolyNote*> sounding;
            for (int f = 0; f < S.frames; ++f)
            {
                if (! active[(size_t) f]) continue;
                sounding.clear();
                for (auto& n : a.notes) if (f >= n.firstFrame && f <= n.lastFrame()) sounding.push_back (&n);
                const float* X = S.frame (f);
                float* out = D.frame (f);
                // JUCE's real-only layout: bin k at [2k, 2k+1] for k = 0..fftSize/2, mirrored above
                for (int k = 1; k < bins - 1; ++k)
                {
                    const float mag = magAt (X, k);
                    float claimed = 0;
                    for (auto* n : sounding) claimed += expected (*n, f, k, binHz);
                    if (claimed <= 0) continue;
                    const float denom = juce::jmax (mag, claimed);
                    float delta = 0;                    // the factor the bin changes by (output = X * (1 + delta))
                    for (auto* n : edited)
                    {
                        int h = 1;
                        const float e = expected (*n, f, k, binHz, &h);
                        if (e <= 0) continue;
                        const float share = juce::jlimit (0.0f, 1.0f, e / denom);
                        float g;
                        if (n->muted || std::abs (n->shift) > 1.0e-6) g = 0.0f;     // taken out (a new pitch plays it again)
                        else g = juce::Decibels::decibelsToGain (n->gainDb + n->harmDb[(size_t) juce::jlimit (1, maxHarm, h) - 1]);
                        delta += share * (g - 1.0f);
                    }
                    out[2 * k] = X[2 * k] * delta;
                    out[2 * k + 1] = X[2 * k + 1] * delta;
                    // the mirrored half
                    out[2 * (fftSize - k)] = out[2 * k];
                    out[2 * (fftSize - k) + 1] = -out[2 * k + 1];
                }
            }
            inverseAdd (D, audio.getWritePointer (ch), len, active);
        }

        // notes at a new pitch: played again from their harmonics, timbre and vibrato kept
        std::vector<double> mono;
        for (auto* n : edited)
        {
            if (n->muted || std::abs (n->shift) < 1.0e-6) continue;
            const double ratio = std::pow (2.0, n->shift / 12.0);
            const float gain = juce::Decibels::decibelsToGain (n->gainDb);
            std::array<double, maxHarm> phase {};
            const int nf = (int) n->f0.size();
            // samples from the first frame's centre to the last's
            const auto centre = [&] (int i) { return (double) frameStart (n->firstFrame + i) + fftSize * 0.5; };
            const auto s0 = (juce::int64) std::ceil (centre (0)), s1 = (juce::int64) std::floor (centre (nf - 1));
            for (juce::int64 t = std::max<juce::int64> (0, s0); t <= s1 && t < len; ++t)
            {
                const double pos = ((double) t - centre (0)) / hopSize;
                const int i = juce::jlimit (0, nf - 1, (int) std::floor (pos));
                const int j = juce::jmin (nf - 1, i + 1);
                const double u = juce::jlimit (0.0, 1.0, pos - i);
                const double f0 = (1.0 - u) * n->f0[(size_t) i] + u * n->f0[(size_t) j];
                // fade in and out over the first and last two frames, as the analysis window does
                const double edge = juce::jlimit (0.0, 1.0, juce::jmin (pos, (double) (nf - 1) - pos) / 2.0);
                double v = 0;
                for (int h = 1; h <= maxHarm; ++h)
                {
                    const double hz = h * f0 * ratio;
                    if (hz >= fs * 0.45) break;
                    // the level the note's envelope has at the new frequency (formants kept)
                    const double ai = envelopeAt (*n, i, hz), aj = envelopeAt (*n, j, hz);
                    const double amp = ((1.0 - u) * ai + u * aj) * 4.0 / fftSize * gain * juce::Decibels::decibelsToGain (n->harmDb[(size_t) h - 1]);
                    phase[(size_t) h - 1] += juce::MathConstants<double>::twoPi * hz / fs;
                    v += amp * std::sin (phase[(size_t) h - 1]);
                }
                v *= edge * edge * (3.0 - 2.0 * edge);   // smoothstep
                // spread over the channels as the note sat in them (equal here: the analysis is the mono mix)
                for (int ch = 0; ch < chans; ++ch) audio.getWritePointer (ch)[t] += (float) v;
            }
        }
    }

    /** Mono mix of a buffer, for the analysis. */
    inline std::vector<float> monoOf (const juce::AudioBuffer<float>& b)
    {
        std::vector<float> m ((size_t) b.getNumSamples(), 0.0f);
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            const float* p = b.getReadPointer (ch);
            for (int i = 0; i < b.getNumSamples(); ++i) m[(size_t) i] += p[i] / (float) b.getNumChannels();
        }
        return m;
    }
}
