// Included by EngineSelfTest.cpp. Group 240: a movie's channels come in as they are, each knows its speaker, and they go
// onto tracks of their own.

#include "../src/engine/AudioCodec.h"
#include "../src/model/SplitChannels.h"
#include "../src/video/Video.h"
#include "MovieMaker.h"

namespace splitchannelstest
{
    namespace cn = tonkori::channelnames;
    namespace sc = tonkori::splitchannels;
    namespace V = tonkori::video;

    /** How much of a tone is in a channel, 1 being all of it as the movie maker wrote it. */
    inline double toneIn (const juce::AudioBuffer<float>& b, int ch, double hertz, double rate, int from = 4800, int n = 24000)
    {
        double re = 0, im = 0;
        n = juce::jmin (n, b.getNumSamples() - from);
        for (int i = 0; i < n; ++i)
        {
            const double a = 2.0 * juce::MathConstants<double>::pi * hertz * i / rate;
            re += b.getSample (ch, from + i) * std::cos (a);
            im += b.getSample (ch, from + i) * std::sin (a);
        }
        return n > 0 ? 2.0 * std::sqrt (re * re + im * im) / n / 0.1 : 0.0;
    }

    /** Each channel holds its own tone and no other: empty when so, else what is wrong. */
    inline juce::String onlyTheirOwn (const juce::AudioBuffer<float>& b, const std::vector<double>& tones, double rate, double tolerance)
    {
        if (b.getNumChannels() != (int) tones.size()) return juce::String (b.getNumChannels()) + " channels of " + juce::String ((int) tones.size());
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (size_t k = 0; k < tones.size(); ++k)
            {
                const double heard = toneIn (b, ch, tones[k], rate), wanted = k == (size_t) ch ? 1.0 : 0.0;
                if (std::abs (heard - wanted) > tolerance)
                    return "channel " + juce::String (ch + 1) + " has " + juce::String (heard, 3) + " of what channel " + juce::String ((int) k + 1) + " should have";
            }
        return {};
    }

    struct Layout { const char* name; const char* names; const char* speakers; };       // FFmpeg's name; the names it should have here; the same as FFmpeg's channels

    inline void movies (const juce::File& dir)
    {
        // every channel as it is in the movie, in a bed's order, and named (7.1 was refused; quad, 3.0, 6.0, 7.0 and
        // wide 7.1 were mixed into other channels)
        static const Layout layouts[] {
            { "stereo", "L R", "FL FR" },                                  { "3.0", "L R C", "FL FR FC" },
            { "2.1", "L R LFE", "FL FR LFE" },                             { "quad", "L R Ls Rs", "FL FR BL BR" },
            { "4.0", "L R C Cs", "FL FR FC BC" },                          { "5.0", "L R C Ls Rs", "FL FR FC BL BR" },
            { "5.0(side)", "L R C Ls Rs", "FL FR FC SL SR" },              { "5.1", "L R C LFE Ls Rs", "FL FR FC LFE BL BR" },
            { "5.1(side)", "L R C LFE Ls Rs", "FL FR FC LFE SL SR" },      { "6.0", "L R C Ls Rs Cs", "FL FR FC SL SR BC" },
            { "hexagonal", "L R C Ls Rs Cs", "FL FR FC BL BR BC" },        { "7.0", "L R C Lss Rss Lrs Rrs", "FL FR FC SL SR BL BR" },
            { "7.1", "L R C LFE Lss Rss Lrs Rrs", "FL FR FC LFE SL SR BL BR" },
            { "7.1(wide)", "L R C LFE Ls Rs Lc Rc", "FL FR FC LFE BL BR FLC FRC" },
            { "6 channels", "1 2 3 4 5 6", "" } };
        juce::StringArray wrong, wrongFile;
        for (auto& l : layouts)
        {
            const auto movie = dir.getChildFile ("sound.mov");
            if (auto e = moviemaker::write (movie, 1.0, { { l.name } }); e.isNotEmpty()) { wrong.add (juce::String (l.name) + ": not made (" + e + ")"); continue; }
            const auto names = juce::StringArray::fromTokens (l.names, " ", {});
            std::vector<double> tones;
            const auto speakers = juce::StringArray::fromTokens (l.speakers, " ", {});
            for (int i = 0; i < names.size(); ++i)
                tones.push_back (moviemaker::hertzOf (speakers.isEmpty() ? AV_CHAN_NONE : av_channel_from_string (speakers[i].toRawUTF8()), i));

            juce::String err;
            const auto wav = dir.getChildFile ("sound.wav");
            auto vf = V::VideoFile::open (movie, err);
            double rate = 0;
            if (vf == nullptr || vf->getInfo().audio.size() != 1) { wrong.add (juce::String (l.name) + ": not opened " + err); continue; }
            if (vf->getInfo().audio[0].names != names) wrong.add (juce::String (l.name) + ": the movie's channels are called " + vf->getInfo().audio[0].names.joinIntoString (" "));
            if (! vf->extractAudio (vf->getInfo().audio[0].index, wav, 48000.0, {}, err)) wrong.add (juce::String (l.name) + ": " + err);
            else
            {
                const auto said = cn::of (wav, names.size());
                if (said != names) wrong.add (juce::String (l.name) + ": the file's channels are called " + said.joinIntoString (" "));
                if (auto e = onlyTheirOwn (readAll (wav, rate), tones, 48000.0, 1.0e-3); e.isNotEmpty()) wrong.add (juce::String (l.name) + ": " + e);
            }
            // the same sound brought in as a sound file
            const auto wav2 = dir.getChildFile ("sound2.wav");
            if (auto r = tonkori::codec::decodeToWav (movie, wav2, {}); r.failed()) wrongFile.add (juce::String (l.name) + ": " + r.getErrorMessage());
            else if (auto e = onlyTheirOwn (readAll (wav2, rate), tones, 48000.0, 1.0e-3); e.isNotEmpty()) wrongFile.add (juce::String (l.name) + ": " + e);
            else if (cn::of (wav2, names.size()) != names) wrongFile.add (juce::String (l.name) + ": called " + cn::of (wav2, names.size()).joinIntoString (" "));
        }
        check (wrong.isEmpty(), "A movie's channels: 15 layouts, each channel untouched, in a bed's order, named" + (wrong.isEmpty() ? juce::String() : ": " + wrong.joinIntoString ("; ")));
        check (wrongFile.isEmpty(), "A sound file's channels, where Tonkori converts it: the same" + (wrongFile.isEmpty() ? juce::String() : ": " + wrongFile.joinIntoString ("; ")));

        // 5.1 as a delivered movie has it (AAC), beside its stereo mix, at another rate than the session's
        {
            const auto movie = dir.getChildFile ("delivered.mp4");
            const auto e = moviemaker::write (movie, 1.0, { { "stereo", "aac" }, { "5.1", "aac" } });
            juce::String err = e;
            auto vf = e.isEmpty() ? V::VideoFile::open (movie, err) : nullptr;
            juce::String bad = vf == nullptr ? err : vf->getInfo().audio.size() != 2 ? juce::String ("streams") : juce::String();
            if (bad.isEmpty())
            {
                const auto wav = dir.getChildFile ("delivered.wav");
                if (! vf->extractAudio (vf->getInfo().audio[1].index, wav, 96000.0, {}, err)) bad = err;
                else
                {
                    double rate = 0;
                    std::vector<double> tones;
                    for (auto* s : { "FL", "FR", "FC", "BL", "BR" }) tones.push_back (moviemaker::hertzOf (av_channel_from_string (s), 0));
                    auto b = readAll (wav, rate);
                    if (b.getNumChannels() != 6 || std::abs (rate - 96000.0) > 0.1) bad = juce::String (b.getNumChannels()) + " channels at " + juce::String (rate);
                    else
                    {
                        // (the encoder keeps the LFE under 120 Hz, so its tone is not looked for)
                        juce::AudioBuffer<float> five (5, b.getNumSamples());
                        for (int k = 0; k < 5; ++k) five.copyFrom (k, 0, b, k < 3 ? k : k + 1, 0, b.getNumSamples());
                        bad = onlyTheirOwn (five, tones, 96000.0, 0.05);
                    }
                }
            }
            check (bad.isEmpty(), "A movie with a stereo mix and 5.1, both AAC: the 5.1 comes in as six channels, at the session's rate" + (bad.isEmpty() ? juce::String() : ": " + bad));
        }
    }

    inline void names (const juce::File& dir)
    {
        // a file made before the names were written (or by another app): its speaker positions name the channels
        const auto old = dir.getChildFile ("old.wav");
        auto writeMulti = [&] (const juce::File& f, int channels)
        {
            f.deleteFile();
            juce::WavAudioFormat w;
            std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (new juce::FileOutputStream (f), 48000.0, (unsigned) channels, 32, {}, 0));
            juce::AudioBuffer<float> b (channels, 48000);
            for (int c = 0; c < channels; ++c) for (int i = 0; i < 48000; ++i) b.setSample (c, i, moviemaker::sampleOf (moviemaker::hertzOf (AV_CHAN_NONE, c), i, 48000.0));
            wr->writeFromAudioSampleBuffer (b, 0, 48000);
        };
        writeMulti (old, 6);
        check (cn::of (old, 6).joinIntoString (" ") == "L R C LFE Ls Rs", "Channel names: a 5.1 file that Tonkori wrote before it named them (" + cn::of (old, 6).joinIntoString (" ") + ")");
        check (cn::fromMask (0x63f).joinIntoString (" ") == "L R C LFE Lrs Rrs Lss Rss" && cn::fromMask (0x60f).joinIntoString (" ") == "L R C LFE Ls Rs", "Channel names: a 7.1 WAV with its rears first, a 5.1 with sides");

        // a recorder's names
        cn::write (old, { "Boom", "Lav 1", "Lav 2", "Mix L", "Mix R", "Plant" }, true);
        check (cn::of (old, 6).joinIntoString ("|") == "Boom|Lav 1|Lav 2|Mix L|Mix R|Plant", "Channel names: a recorder's own come first");
        double rate = 0;
        check (readAll (old, rate).getNumSamples() == 48000, "Channel names: the file is whole after they are written");

        // a file over 4 GB (its header alone): the names go in, its 64-bit size is put right
        {
            const auto big = dir.getChildFile ("big.wav");
            big.deleteFile();
            {
                juce::FileOutputStream o (big);
                auto id = [&] (const char* s) { o.write (s, 4); };
                id ("RF64"); o.writeInt (-1); id ("WAVE");
                id ("ds64"); o.writeInt (28); o.writeInt64 (80 + 60 - 8 + 24); o.writeInt64 (24); o.writeInt64 (1); o.writeInt (0);
                id ("fmt "); o.writeInt (40); o.writeShort ((short) 0xfffe); o.writeShort (6); o.writeInt (48000); o.writeInt (48000 * 24); o.writeShort (24); o.writeShort (32);
                o.writeShort (22); o.writeShort (32); o.writeInt (0x3f); o.writeInt (3); o.writeInt (0x00100000); o.writeInt ((int) 0xaa000080); o.writeInt (0x719b3800);
                id ("data"); o.writeInt (-1);
                for (int i = 0; i < 6; ++i) o.writeFloat (0.0f);
            }
            const bool ok = cn::write (big, { "L", "R", "C", "LFE", "Lss", "Rss" }, true);
            juce::FileInputStream in (big);
            in.setPosition (20);
            const auto riff = in.readInt64();
            check (ok && riff == big.getSize() - 8 && cn::of (big, 6).joinIntoString (" ") == "L R C LFE Lss Rss",
                   "Channel names: written into a file with 64-bit sizes (" + juce::String (riff) + " of " + juce::String (big.getSize() - 8) + ", " + cn::of (big, 6).joinIntoString (" ") + ")");
        }
    }

    inline void clips (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        const auto file = dir.getChildFile ("clip 5.1.wav");
        juce::String err;
        moviemaker::write (dir.getChildFile ("clip.mov"), 2.0, { { "5.1" } });
        if (auto vf = V::VideoFile::open (dir.getChildFile ("clip.mov"), err)) vf->extractAudio (vf->getInfo().audio[0].index, file, rate, {}, err);

        auto fresh = [&]
        {
            auto e = aaftest::freshEdit (engine, dir.getChildFile ("split.tracktionedit"));
            e->ensureNumberOfAudioTracks (2);
            te::getAudioTracks (*e)[0]->setName ("Film");
            te::getAudioTracks (*e)[1]->setName ("Music");
            e->getUndoManager().clearUndoHistory();
            return e;
        };
        // (a reversed clip plays a copy of its file, made by a job: every render waits for it, as the app's do)
        auto render = [&] (te::Edit& e, const char* name, double seconds)
        {
            tonkori::renderready::waitFor (e, false, 20.0);
            return renderEdit (engine, e, dir.getChildFile (name), rate, seconds);
        };
        auto add = [&] (te::Edit& e, const juce::File& f, double at, double length, double offset) -> te::WaveAudioClip*
        {
            return te::getAudioTracks (e)[0]->insertWaveClip ("Film", f, { { te::TimePosition::fromSeconds (at), te::TimePosition::fromSeconds (at + length) }, te::TimeDuration::fromSeconds (offset) }, false).get();
        };
        auto differ = [] (const juce::AudioBuffer<float>& a, std::function<float (int, int)> wanted)
        {
            float worst = 0.0f;
            for (int ch = 0; ch < a.getNumChannels(); ++ch) for (int i = 0; i < a.getNumSamples(); ++i) worst = juce::jmax (worst, std::abs (a.getSample (ch, i) - wanted (ch, i)));
            return worst;
        };
        const float half = juce::MathConstants<float>::sqrt2 * 0.5f;
        auto stereoOf = [half] (const juce::AudioBuffer<float>& six) -> std::function<float (int, int)>
        {
            return [&six, half] (int ch, int i) { return six.getSample (ch, i) + half * (six.getSample (2, i) + six.getSample (3, i)) + six.getSample (4 + ch, i); };
        };

        // plain, then with everything a clip can carry: the split plays what the clip played
        for (int go = 0; go < 3; ++go)
        {
            auto e = fresh();
            const te::WaveAudioClip::Ptr c (add (*e, file, 0.25, 1.0, 0.3));
            const juce::String what = go == 0 ? "a plain clip" : go == 1 ? "a clip with fades, gain and an offset, on a track 6 dB down" : "a reversed clip";
            if (go == 1)
            {
                c->setFadeIn (te::TimeDuration::fromSeconds (0.2)); c->setFadeOut (te::TimeDuration::fromSeconds (0.3)); c->setGainDB (-4.0f);
                te::getAudioTracks (*e)[0]->getVolumePlugin()->setVolumeDb (-6.0f);
            }
            if (go == 2) c->setIsReversed (true);
            const auto before = render (*e, "split-before.wav", 1.5);
            for (auto how : { sc::Split::frontPair, sc::Split::allMono })
            {
                e->getUndoManager().beginNewTransaction ("split");
                const auto res = sc::split (*e, { c.get() }, how);
                const auto tracks = te::getAudioTracks (*e);
                const bool pair = how == sc::Split::frontPair;
                const juce::String wanted = pair ? "Film|Film L R|Film C|Film LFE|Film Ls|Film Rs|Music" : "Film|Film L|Film R|Film C|Film LFE|Film Ls|Film Rs|Music";
                juce::StringArray names;
                for (auto* t : tracks) names.add (t->getName());
                if (go == 0)
                    check (names.joinIntoString ("|") == wanted && res.clips == 1 && c->isMuted(), juce::String ("Split Channels") + (pair ? ", the front pair in stereo" : ", all in mono")
                           + ": a track for each under the clip's, named, the clip muted (" + names.joinIntoString ("|") + ")");
                const auto after = render (*e, "split-after.wav", 1.5);
                // (the muted clip still makes the mix six channels wide: the first two are what a stereo output plays)
                const auto wantedMix = stereoOf (before);
                const float worst = before.getNumChannels() == 6 && after.getNumChannels() >= 2 ? differ (after, [&] (int ch, int i) { return ch < 2 ? wantedMix (ch, i) : 0.0f; }) : 1.0f;
                check (worst < 2.0e-5f, "Split Channels: " + what + (pair ? ", pair in stereo" : ", all in mono") + ": in stereo, each channel at its side at the level it had, C and LFE 3 dB down in both (off by "
                       + juce::String (worst, 7) + "; " + juce::String (before.getNumChannels()) + " channels before, " + juce::String (after.getNumChannels()) + " after)");
                e->getUndoManager().undo();
                check (te::getAudioTracks (*e).size() == 2 && ! c->isMuted() && te::getAudioTracks (*e)[0]->getClips().contains (c.get()), "Split Channels: one Undo takes it all back (" + what + ")");
            }
        }

        // split at once after reversing, before the reversed copy is made: Undo takes back the split and no more
        {
            auto e = fresh();
            auto& um = e->getUndoManager();
            const auto other = dir.getChildFile ("clip again.wav");
            file.copyFileTo (other);
            const te::WaveAudioClip::Ptr c (add (*e, other, 0.0, 1.0, 0.0));
            um.beginNewTransaction ("reverse");
            c->setIsReversed (true);
            um.beginNewTransaction ("split");
            const auto res = sc::split (*e, { c.get() }, sc::Split::allMono);
            // (a render that cannot have the copy yet stops without one)
            renderEdit (engine, *e, dir.getChildFile ("split-early.wav"), rate, 1.0);
            um.undo();
            const auto on = te::getAudioTracks (*e)[0]->getClips();
            check (res.newTracks == 6 && te::getAudioTracks (*e).size() == 2 && on.contains (c.get()) && c->getIsReversed() && ! c->isMuted(),
                   "Split Channels: right after Reverse, one Undo takes back the split alone (" + juce::String (te::getAudioTracks (*e).size()) + " tracks, " + juce::String (on.size())
                   + " clip" + (c->getIsReversed() ? ", still reversed)" : ", no longer reversed)"));
        }

        // stereo: two monos that add up to it, sample for sample
        {
            const auto st = dir.getChildFile ("st.wav");
            juce::AudioBuffer<float> b (2, 48000);
            juce::Random r (7);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 48000; ++i) b.setSample (ch, i, r.nextFloat() * 0.5f - 0.25f);
            writeWav (st, b, rate, 32);
            auto e = fresh();
            auto* c = add (*e, st, 0.0, 1.0, 0.0);
            const auto before = render (*e, "split-before.wav", 1.0);
            const auto none = sc::split (*e, { c }, sc::Split::frontPair);
            check (none.clips == 0 && none.single == 1 && te::getAudioTracks (*e).size() == 2 && ! c->isMuted(), "Split Channels: a stereo clip has only its front pair, so nothing is done");
            const auto res = sc::split (*e, { c }, sc::Split::allMono);
            const auto after = render (*e, "split-after.wav", 1.0);
            const float worst = after.getNumChannels() == 2 ? differ (after, [&] (int ch, int i) { return before.getSample (ch, i); }) : 1.0f;
            check (res.newTracks == 2 && worst < 1.0e-6f, "Split Channels: a stereo clip in two monos sounds as it did (off by " + juce::String (worst, 8) + ")");
            // a part is one channel: there is nothing left to split
            juce::Array<te::AudioClipBase*> part;
            for (auto* m : res.made) part.add (dynamic_cast<te::AudioClipBase*> (m));
            check (sc::split (*e, part, sc::Split::allMono).clips == 0, "Split Channels: a clip that plays one channel is left alone");
        }

        // two clips on a track share its new tracks; channels nobody named go by number, all heard in the middle
        {
            auto e = fresh();
            auto* a = add (*e, file, 0.0, 0.5, 0.0);
            auto* b = add (*e, file, 1.0, 0.5, 0.5);
            const auto res = sc::split (*e, { a, b }, sc::Split::frontPair);
            check (res.clips == 2 && res.newTracks == 5 && te::getAudioTracks (*e)[1]->getClips().size() == 2, "Split Channels: two clips of a track share the new tracks (" + res.describe() + ")");

            const auto plain = dir.getChildFile ("numbered.wav");
            moviemaker::write (dir.getChildFile ("numbered.mov"), 1.0, { { "6 channels" } });
            if (auto vf = V::VideoFile::open (dir.getChildFile ("numbered.mov"), err)) vf->extractAudio (vf->getInfo().audio[0].index, plain, rate, {}, err);
            auto e2 = fresh();
            const auto r2 = sc::split (*e2, { add (*e2, plain, 0.0, 1.0, 0.0) }, sc::Split::frontPair);
            check (r2.names.joinIntoString (" ") == "1 2 3 4 5 6" && r2.newTracks == 6, "Split Channels: six channels that nothing names go by number (" + r2.names.joinIntoString (" ") + ")");
        }
    }

    inline void tests (te::Engine& engine, const juce::File& root)
    {
        const auto dir = root.getChildFile ("split channels");
        dir.deleteRecursively();
        dir.createDirectory();
        movies (dir);
        names (dir);
        clips (engine, dir);
        dir.deleteRecursively();
    }
}
