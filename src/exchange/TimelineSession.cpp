#include "TimelineSession.h"
#include "ExchangeMedia.h"
#include "../model/ClipFades.h"
#include "../model/FadeSpec.h"
#include "../engine/Resample.h"
#include "Mxf.h"

namespace tonkori::exchange::tl
{
namespace
{
    struct SourceInfo { int channels = 0; double rate = 0; juce::int64 length = 0; bool isFloat = false; int bits = 24; };

    SourceInfo infoOf (const juce::File& f, juce::AudioFormatManager& fm)
    {
        SourceInfo i;
        if (! f.existsAsFile()) return i;
        if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (f) })
        {
            i.channels = (int) r->numChannels;
            i.rate = r->sampleRate;
            i.length = r->lengthInSamples;
            i.isFloat = r->usesFloatingPointData;
            i.bits = (int) r->bitsPerSample;
        }
        return i;
    }

    bool isAllInOrder (const std::vector<int>& ch, int count)
    {
        if (ch.empty()) return true;
        if ((int) ch.size() != count) return false;
        for (int i = 0; i < count; ++i) if (ch[(size_t) i] != i) return false;
        return true;
    }

    /** A source written as a WAV at `rate`, its BWF timestamp kept (scaled when the rate changes). */
    bool convertToWav (const juce::File& in, const juce::File& out, int rate, juce::AudioFormatManager& fm,
                       const std::function<bool (juce::int64)>& advance)
    {
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (in));
        if (r == nullptr) return false;
        const int ch = (int) r->numChannels;
        const bool resample = std::abs (r->sampleRate - rate) > 0.5;
        const bool asFloat = resample || r->usesFloatingPointData || r->bitsPerSample > 24;
        const int bits = asFloat ? 32 : (r->bitsPerSample <= 16 ? 16 : 24);

        std::unordered_map<juce::String, juce::String> meta;
        const auto ref = r->metadataValues.getValue (juce::WavAudioFormat::bwavTimeReference, {}).getLargeIntValue();
        if (ref > 0)
            meta[juce::WavAudioFormat::bwavTimeReference] = (juce::String (resample ? (juce::int64) std::llround ((double) ref * rate / r->sampleRate) : ref));
        for (auto key : { juce::WavAudioFormat::bwavDescription, juce::WavAudioFormat::bwavOriginator })
            if (auto v = r->metadataValues.getValue (key, {}); v.isNotEmpty()) meta[key] = v;

        out.deleteFile();
        std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (out);
        if (! static_cast<juce::FileOutputStream*> (os.get())->openedOk()) return false;
        juce::WavAudioFormat wav;
        auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (ch).withBitsPerSample (bits)
                        .withMetadataValues (meta);
        if (asFloat) opts = opts.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        auto w = wav.createWriterFor (os, opts);
        if (w == nullptr) return false;

        const int block = 32768;
        juce::AudioBuffer<float> buf (ch, block);
        if (! resample)
        {
            for (juce::int64 pos = 0; pos < r->lengthInSamples; pos += block)
            {
                const int n = (int) juce::jmin ((juce::int64) block, r->lengthInSamples - pos);
                r->read (&buf, 0, n, pos, true, true);
                if (! w->writeFromAudioSampleBuffer (buf, 0, n)) return false;
                if (advance && ! advance (n)) return false;
            }
            return true;
        }

        src::Resampler rs;
        if (! rs.prepare ((int) std::lround (r->sampleRate), rate, ch)) return false;
        std::vector<std::vector<float>> o ((size_t) ch);
        auto flush = [&]
        {
            const int n = (int) o[0].size();
            if (n == 0) return true;
            std::vector<const float*> ptrs;
            for (auto& v : o) ptrs.push_back (v.data());
            const bool ok = w->writeFromFloatArrays (ptrs.data(), ch, n);
            for (auto& v : o) v.clear();
            return ok;
        };
        for (juce::int64 pos = 0; pos < r->lengthInSamples; pos += block)
        {
            const int n = (int) juce::jmin ((juce::int64) block, r->lengthInSamples - pos);
            r->read (&buf, 0, n, pos, true, true);
            rs.process (buf.getArrayOfReadPointers(), n, o);
            if (! flush()) return false;
            if (advance && ! advance (n)) return false;
        }
        rs.finish (o);
        return flush();
    }
}

//==============================================================================
Timeline snapshot (te::Edit& edit, int sampleRate, juce::PropertiesFile* props, Report& report)
{
    Timeline t;
    t.title = edit.getName();
    t.sampleRate = juce::jmax (8000, sampleRate);
    t.rateIndex = tc::rateIndex (edit, props);
    t.startSamples = samplesOf (tc::startSeconds (edit), t.sampleRate);
    auto& fm = edit.engine.getAudioFileFormatManager().readFormatManager;
    std::map<juce::String, SourceInfo> infos;
    int notAudio = 0, processed = 0, panned = 0;

    for (auto* at : te::getAudioTracks (edit))
    {
        Track tr;
        tr.name = at->getName();
        tr.muted = at->isMuted (false);
        if (auto* vp = at->getVolumePlugin())
        {
            tr.volumeDb = vp->getVolumeDb();
            tr.pan = vp->getPan();
        }

        for (auto* c : at->getClips())
        {
            auto* wc = dynamic_cast<te::WaveAudioClip*> (c);
            if (wc == nullptr) { ++notAudio; continue; }

            Clip k;
            k.name = wc->getName();
            k.file = wc->getOriginalFile();
            k.sourceName = k.file.getFileName();
            const auto pos = wc->getPosition();
            k.start = samplesOf (pos.getStart().inSeconds(), t.sampleRate);
            const auto end = samplesOf (pos.getEnd().inSeconds(), t.sampleRate);
            k.length = end - k.start;
            k.offset = juce::jmax ((juce::int64) 0, samplesOf (pos.getOffset().inSeconds(), t.sampleRate));
            if (k.length <= 0) continue;

            const auto key = k.file.getFullPathName();
            if (infos.count (key) == 0) infos[key] = infoOf (k.file, fm);
            const auto& info = infos[key];
            for (auto& ci : wc->getActiveChannelConfiguration())
                if (ci.indexInDevice >= 0) k.channels.push_back (ci.indexInDevice);
            if (isAllInOrder (k.channels, info.channels)) k.channels.clear();

            const auto in = fades::effective (*wc, true), out = fades::effective (*wc, false);
            k.fadeIn = { juce::jlimit ((juce::int64) 0, k.length, samplesOf (in.first.inSeconds(), t.sampleRate)), in.second.toString() };
            k.fadeOut = { juce::jlimit ((juce::int64) 0, k.length, samplesOf (out.first.inSeconds(), t.sampleRate)), out.second.toString() };
            k.gainDb = wc->getGainDB();
            k.muted = wc->isMuted();

            if (std::abs (wc->getSpeedRatio() - 1.0) > 1.0e-9 || wc->getIsReversed() || wc->getWarpTime() || wc->isLooping()
                || std::abs (wc->getPitchChange()) > 1.0e-6 || wc->getAutoTempo())
                ++processed;
            if (std::abs (wc->getPan()) > 1.0e-4) ++panned;

            const int nch = k.channels.empty() ? juce::jmax (1, info.channels) : (int) k.channels.size();
            tr.channels = juce::jmax (tr.channels, nch);
            tr.clips.push_back (std::move (k));
        }
        std::stable_sort (tr.clips.begin(), tr.clips.end(), [] (const Clip& a, const Clip& b) { return a.start < b.start; });
        if (! tr.clips.empty()) t.tracks.push_back (std::move (tr));
    }

    for (auto* m : edit.getMarkerManager().getMarkers())
    {
        const auto p = m->getPosition();
        t.markers.push_back ({ m->getName(), samplesOf (p.getStart().inSeconds(), t.sampleRate), samplesOf (p.getLength().inSeconds(), t.sampleRate) });
    }

    if (notAudio > 0) report.note (juce::String (notAudio) + " clip" + (notAudio == 1 ? " isn't" : "s aren't") + " audio (MIDI and others) and " + (notAudio == 1 ? "was" : "were") + " left out");
    if (processed > 0) report.note (juce::String (processed) + " clip" + (processed == 1 ? " is" : "s are") + " stretched, reversed, warped, looped or pitch-shifted: the list places the unprocessed audio");
    if (panned > 0) report.note (juce::String (panned) + " clip" + (panned == 1 ? " has" : "s have") + " clip pan, which the list doesn't carry");
    return t;
}

juce::int64 fileTimecodeSamples (const juce::File& f, int rate)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (f.existsAsFile() ? fm.createReaderFor (f) : nullptr);
    if (r == nullptr || r->sampleRate <= 0) return 0;
    const auto ref = r->metadataValues.getValue (juce::WavAudioFormat::bwavTimeReference, {}).getLargeIntValue();
    if (ref <= 0) return 0;
    return std::abs (r->sampleRate - rate) < 0.5 ? ref : (juce::int64) std::llround ((double) ref * rate / r->sampleRate);
}

//==============================================================================
bool collectMedia (Timeline& t, const MediaOptions& o, Report& report, const std::function<bool (double)>& progress)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    // the distinct sources, in the order the clips first use them
    std::vector<juce::File> sources;
    std::map<juce::String, juce::File> mediaFor;          // source path -> the file the list names
    for (auto& tr : t.tracks)
        for (auto& c : tr.clips)
            if (mediaFor.emplace (c.file.getFullPathName(), juce::File()).second) sources.push_back (c.file);

    juce::int64 total = 1, done = 0;
    std::map<juce::String, SourceInfo> infos;
    for (auto& s : sources) { infos[s.getFullPathName()] = infoOf (s, fm); total += juce::jmax ((juce::int64) 0, infos[s.getFullPathName()].length); }

    const bool createdFolder = (o.mode == MediaOptions::Mode::copy || o.wavOnly) && ! o.folder.isDirectory();
    std::vector<juce::File> written;
    auto fail = [&] (const juce::String& why)
    {
        report.error = why;
        for (auto& w : written) w.deleteFile();
        if (createdFolder) o.folder.deleteRecursively();
        return false;
    };

    std::set<juce::String> names;
    auto uniqueIn = [&] (const juce::File& src)
    {
        auto base = juce::File::createLegalFileName (src.getFileNameWithoutExtension());
        if (base.isEmpty()) base = "Audio";
        auto name = base;
        for (int n = 2; names.count (name.toLowerCase()) > 0; ++n) name = base + " " + juce::String (n);
        names.insert (name.toLowerCase());
        return o.folder.getChildFile (name + ".wav");
    };

    for (auto& src : sources)
    {
        const auto& info = infos[src.getFullPathName()];
        auto& dest = mediaFor[src.getFullPathName()];
        const bool isWav = src.hasFileExtension ("wav;wave;bwf");
        const bool sameRate = std::abs (info.rate - t.sampleRate) < 0.5;

        if (info.channels == 0)
        {
            // missing or unreadable: the list still names it, where it was
            dest = src;
            report.missing.addIfNotAlreadyThere (src.getFullPathName());
            continue;
        }
        if (o.mode == MediaOptions::Mode::refer && (! o.wavOnly || (isWav && sameRate)) && (sameRate || ! o.wavOnly))
        {
            dest = src;
            if (! sameRate) report.note (src.getFileName() + " is at " + juce::String (info.rate / 1000.0, 1) + " kHz, not the list's rate");
            done += info.length;
            ++report.mediaFiles;
            continue;
        }

        if (! o.folder.isDirectory() && ! o.folder.createDirectory()) return fail ("can't create the folder " + o.folder.getFullPathName());
        dest = uniqueIn (src);
        written.push_back (dest);
        if (isWav && sameRate)
        {
            if (! src.copyFileTo (dest)) return fail ("couldn't copy " + src.getFileName() + " (disk full?)");
            done += info.length;
            if (progress && ! progress ((double) done / (double) total)) return fail ("cancelled");
        }
        else
        {
            bool stopped = false;
            const bool ok = convertToWav (src, dest, t.sampleRate, fm, [&] (juce::int64 n)
            {
                done += n;
                if (progress && ! progress ((double) done / (double) total)) { stopped = true; return false; }
                return true;
            });
            if (stopped) return fail ("cancelled");
            if (! ok) return fail ("couldn't write " + dest.getFileName() + " (disk full?)");
        }
        ++report.mediaFiles;
    }

    for (auto& tr : t.tracks)
        for (auto& c : tr.clips)
        {
            c.file = mediaFor[c.file.getFullPathName()];
            c.sourceName = c.file.getFileName();
            if (! c.file.existsAsFile()) ++report.offline;
        }
    if (progress) progress (1.0);
    return true;
}

//==============================================================================
Importer::Importer (Timeline t, const ImportOptions& o) : timeline (std::move (t)), options (o) {}
Importer::~Importer() = default;

bool Importer::prepare (const std::function<bool (double)>& progress)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::map<juce::String, juce::File> found;              // the list's name for a source -> the file here
    std::map<juce::String, juce::File> derived;             // media::combine's cache
    const auto listDir = options.listFile.getParentDirectory();
    int total = juce::jmax (1, timeline.numClips()), n = 0;

    auto locate = [&] (const Clip& c) -> juce::File
    {
        const auto key = c.file.getFullPathName() + "|" + c.sourceName;
        if (auto it = found.find (key); it != found.end()) return it->second;
        juce::File f;
        if (c.file != juce::File() && c.file.existsAsFile()) f = c.file;
        else
        {
            juce::StringArray names;
            if (c.file != juce::File()) names.add (c.file.getFileName());
            if (c.sourceName.isNotEmpty())
            {
                names.addIfNotAlreadyThere (c.sourceName);
                if (! c.sourceName.containsChar ('.'))
                    for (auto* ext : { ".wav", ".WAV", ".bwf", ".aif", ".aiff", ".mxf" }) names.addIfNotAlreadyThere (c.sourceName + ext);
            }
            names.removeEmptyStrings();
            f = media::findAny (names, { listDir, options.searchFolder, options.mediaFolder });
        }
        // MXF media (Media Composer, field recorders): decoded once to WAV beside the session
        if (f.existsAsFile() && f.hasFileExtension ("mxf"))
        {
            options.mediaFolder.createDirectory();
            const auto wav = options.mediaFolder.getNonexistentChildFile (f.getFileNameWithoutExtension(), ".wav", false);
            if (mxf::decodeToWav (f, wav, timeline.rate().fps()).wasOk()) f = wav;
            else { report.note ("Couldn't decode " + f.getFileName()); wav.deleteFile(); f = juce::File(); }
        }
        found[key] = f;
        return f;
    };

    int combined = 0, beforeFile = 0;
    for (auto& tr : timeline.tracks)
        for (auto& c : tr.clips)
        {
            auto f = locate (c);
            if (c.offsetIsSourceTimecode)
            {
                // the list gave the source's timecode: the offset is from the file's own (BWF) timestamp
                c.offset -= f.existsAsFile() ? fileTimecodeSamples (f, timeline.sampleRate) : 0;
                if (c.offset < 0) { c.offset = 0; ++beforeFile; }
                c.offsetIsSourceTimecode = false;
            }
            if (f.existsAsFile() && ! c.channels.empty())
            {
                const auto info = infoOf (f, fm);
                if (! isAllInOrder (c.channels, info.channels))
                {
                    std::vector<std::pair<juce::File, int>> parts;
                    for (auto ch : c.channels) parts.push_back ({ f, ch + 1 });
                    options.mediaFolder.createDirectory();
                    f = media::combine (parts, fm, options.mediaFolder, derived, combined);
                }
                c.channels.clear();
            }
            if (f.existsAsFile()) c.file = f;
            else
            {
                const auto shown = c.file != juce::File() ? c.file.getFullPathName() : c.sourceName;
                report.missing.addIfNotAlreadyThere (shown);
                c.file = media::offlineFile (c.file.getFullPathName(), c.sourceName.isNotEmpty() ? c.sourceName : c.name, options.mediaFolder);
                c.name = c.name.isNotEmpty() ? c.name : c.file.getFileNameWithoutExtension();
                c.channels.clear();
                c.offline = true;                 // placed anyway
            }
            if (progress && ! progress ((double) ++n / total)) { report.error = "cancelled"; return false; }
        }
    if (beforeFile > 0)
        report.note (juce::String (beforeFile) + " clip" + (beforeFile == 1 ? " starts" : "s start") + " before its file's timecode; placed from the file's start");
    prepared = true;
    return true;
}

Report Importer::apply (te::Edit& edit)
{
    if (! prepared) { if (report.error.isEmpty()) report.error = "not read yet"; return report; }
    const int sr = timeline.sampleRate;
    auto& um = edit.getUndoManager();

    // where the list's zero lands in the session
    double shift = 0;
    if (options.takeTimecode)
    {
        tc::setRate (edit, timeline.rateIndex, &um);
        tc::setStart (edit, secondsOf (timeline.startSamples, sr), &um);
    }
    else
        shift = secondsOf (timeline.startSamples, sr) - options.sessionStartSeconds;

    int early = 0;
    for (auto& tr : timeline.tracks)
    {
        auto track = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAudioTracks (edit).getLast()), nullptr);
        if (track == nullptr) continue;
        ++report.tracks;
        track->setName (tr.name.isNotEmpty() ? tr.name : "Track " + juce::String (report.tracks));
        if (tr.muted) track->setMute (true);
        if (auto* vp = track->getVolumePlugin())
        {
            if (std::abs (tr.volumeDb) > 1.0e-6) vp->setVolumeDb ((float) tr.volumeDb);
            if (std::abs (tr.pan) > 1.0e-6) vp->setPan ((float) juce::jlimit (-1.0, 1.0, tr.pan));
        }

        for (auto& c : tr.clips)
        {
            if (c.length <= 0) continue;
            double start = secondsOf (c.start, sr) + shift;
            if (start < 0) { ++early; continue; }
            const te::ClipPosition pos { { te::TimePosition::fromSeconds (start), te::TimePosition::fromSeconds (start + secondsOf (c.length, sr)) },
                                         te::TimeDuration::fromSeconds (secondsOf (juce::jmax ((juce::int64) 0, c.offset), sr)) };
            const bool offline = c.offline;
            auto clip = track->insertWaveClip (c.name.isNotEmpty() ? c.name : c.file.getFileNameWithoutExtension(), c.file, pos, false);
            if (clip == nullptr) continue;
            ++report.clips;
            if (offline) ++report.offline;
            if (c.muted) clip->setMuted (true);
            if (std::abs (c.gainDb) > 1.0e-6) clip->setGainDB ((float) c.gainDb);
            if (c.fadeIn.length > 0)
            {
                fades::setLength (*clip, true, te::TimeDuration::fromSeconds (secondsOf (juce::jmin (c.fadeIn.length, c.length), sr)));
                fades::setSpec (*clip, true, FadeSpec::fromString (c.fadeIn.shape));
                ++report.fades;
            }
            if (c.fadeOut.length > 0)
            {
                fades::setLength (*clip, false, te::TimeDuration::fromSeconds (secondsOf (juce::jmin (c.fadeOut.length, c.length), sr)));
                fades::setSpec (*clip, false, FadeSpec::fromString (c.fadeOut.shape));
                ++report.fades;
            }
        }
    }

    auto& mm = edit.getMarkerManager();
    for (auto& m : timeline.markers)
    {
        const double at = secondsOf (m.position, sr) + shift;
        if (at < 0) continue;
        if (auto mk = mm.createMarker (-1, te::TimePosition::fromSeconds (at), te::TimeDuration::fromSeconds (secondsOf (juce::jmax ((juce::int64) 0, m.length), sr)), nullptr))
        {
            mk->setName (m.name.isNotEmpty() ? m.name : "Marker");
            ++report.markers;
        }
    }

    if (early > 0)
        report.note (juce::String (early) + " clip" + (early == 1 ? " is" : "s are") + " timed before the session's start timecode and " + (early == 1 ? "was" : "were") + " left out");
    report.ok = true;
    return report;
}
}
