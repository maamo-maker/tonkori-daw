#include "AafImport.h"
#include "../model/ClipFades.h"
#include "../model/GainLine.h"
#include "../model/Timecode.h"
#include "../video/Video.h"

#include <libaaf.h>

namespace tonkori::exchange
{
namespace
{
    double toDouble (const aafRational_t* r, double fallback = 0.0)
    {
        return r != nullptr && r->denominator != 0 ? (double) r->numerator / (double) r->denominator : fallback;
    }

    double toDouble (const aafRational_t& r, double fallback = 0.0) { return toDouble (&r, fallback); }

    /** Edit units at an edit rate -> seconds. */
    double seconds (aafPosition_t units, const aafRational_t* editRate)
    {
        const double rate = toDouble (editRate, 0.0);
        return rate > 0.0 ? (double) units / rate : 0.0;
    }

    juce::String str (const char* s) { return s != nullptr ? juce::String::fromUTF8 (s) : juce::String(); }

    /** LibAAF reports curve types as interpolation flags; map them to Tonkori fade shapes. */
    FadeSpec fadeShape (uint32_t flags, bool crossfade)
    {
        if (flags & AAFI_INTERPOL_LINEAR)   return FadeSpec::fromString ("linear");
        if (flags & AAFI_INTERPOL_POWER)    return FadeSpec::fromString ("equalPower");
        if (flags & AAFI_INTERPOL_LOG)      return FadeSpec::fromString ("exponential -0.6");
        if (flags & AAFI_INTERPOL_BSPLINE)  return FadeSpec::fromString ("sCurve 0.35");
        return FadeSpec::fromString (crossfade ? "equalPower" : "linear");
    }

    double gainToDb (double g) { return g > 1.0e-7 ? 20.0 * std::log10 (g) : -144.0; }

    struct Session
    {
        te::Edit* edit = nullptr;          // set when applying (message thread)
        AAF_Iface* aafi;
        const AafOptions& options;
        AafReport& report;
        juce::AudioFormatManager formats;
        std::map<juce::String, juce::File> derived;   // "file|channel;..." -> combined file

        juce::File aafFile;

        std::map<const aafiAudioClip*, juce::File> sources;   // worked out before applying

        Session (AAF_Iface* a, const AafOptions& o, AafReport& r, const juce::File& file)
            : aafi (a), options (o), report (r), aafFile (file)
        {
            formats.registerBasicFormats();
        }

        //==============================================================================
        /** Embedded media to WAV; linked media checked. */
        void prepareMedia()
        {
            options.mediaFolder.createDirectory();
            for (auto* ef = aafi->Audio->essenceFiles; ef != nullptr; ef = ef->next)
            {
                if (ef->is_embedded && ef->usable_file_path == nullptr)
                {
                    // WAV media comes out as an exact copy: LibAAF's rewritten header is always integer
                    // PCM, which would turn 32-bit float media into noise. AIFC and raw PCM are converted.
                    char* out = nullptr;
                    const auto format = ef->type == AAFI_ESSENCE_TYPE_WAVE ? AAFI_EXTRACT_DEFAULT : AAFI_EXTRACT_WAV;
                    if (aafi_extractAudioEssenceFile (aafi, ef, format, options.mediaFolder.getFullPathName().toRawUTF8(),
                                                      0, 0, nullptr, &out) == 0 && out != nullptr)
                    {
                        ef->usable_file_path = out;      // LibAAF frees it on release
                        ++report.extracted;
                    }
                    else report.notes.add ("Couldn't extract the embedded media \"" + str (ef->unique_name) + "\"");
                }
                if (! ef->is_embedded && (ef->usable_file_path == nullptr || ! juce::File (str (ef->usable_file_path)).existsAsFile()))
                    if (auto found = findLinked (*ef); found.existsAsFile())
                    {
                        if (ef->usable_file_path != nullptr) free (ef->usable_file_path);
                        ef->usable_file_path = strdup (found.getFullPathName().toRawUTF8());   // LibAAF frees it
                    }
                if (ef->usable_file_path == nullptr || ! juce::File (str (ef->usable_file_path)).existsAsFile())
                {
                    const auto shown = str (ef->original_file_path).isNotEmpty() ? juce::URL::removeEscapeChars (str (ef->original_file_path)) : str (ef->unique_name);
                    report.missing.addIfNotAlreadyThere (shown);
                }
            }
        }

        /** Linked media LibAAF didn't find: its path relative to the AAF ("./sub/x.wav", "../res/x.wav"),
            then its name in the AAF's folder and sub-folders, and in the folder chosen. */
        juce::File findLinked (const aafiAudioEssenceFile& ef) const
        {
            auto path = juce::URL::removeEscapeChars (str (ef.original_file_path)).replaceCharacter ('\\', '/');
            if (path.startsWithIgnoreCase ("file://")) path = path.substring (7);
            const auto aafDir = aafFile.getParentDirectory();
            if (path.startsWith ("./") || path.startsWith ("../"))
                if (auto f = aafDir.getChildFile (path); f.existsAsFile()) return f;

            juce::StringArray names;
            names.addIfNotAlreadyThere (path.fromLastOccurrenceOf ("/", false, false));
            names.addIfNotAlreadyThere (str (ef.unique_name));
            names.addIfNotAlreadyThere (str (ef.name));
            names.removeEmptyStrings();

            for (auto& folder : { aafDir, options.searchFolder })
            {
                if (! folder.isDirectory()) continue;
                for (auto& n : names)
                {
                    int budget = 5000;                          // folders looked into, at most
                    if (auto f = findByName (folder, n, 3, budget); f != juce::File()) return f;
                }
            }
            return {};
        }

        /** A file by name in a folder or its sub-folders, a few levels down (an AAF on the Desktop
            mustn't trigger a search of everything below it). */
        static juce::File findByName (const juce::File& dir, const juce::String& name, int depth, int& budget)
        {
            if (auto f = dir.getChildFile (name); f.existsAsFile()) return f;
            if (depth <= 0) return {};
            for (const auto& entry : juce::RangedDirectoryIterator (dir, false, "*", juce::File::findDirectories))
            {
                if (--budget <= 0) return {};
                if (auto f = findByName (entry.getFile(), name, depth - 1, budget); f != juce::File()) return f;
            }
            return {};
        }

        static juce::File fileOf (const aafiAudioEssenceFile* ef)
        {
            return ef != nullptr && ef->usable_file_path != nullptr ? juce::File (str (ef->usable_file_path)) : juce::File();
        }

        /** The file a clip plays: the source itself, or one written from several sources
            (multi-mono) or from one channel of a multichannel source. */
        juce::File sourceFor (aafiAudioClip& clip)
        {
            std::vector<std::pair<juce::File, int>> parts;    // file, channel (0 = all)
            for (auto* p = clip.essencePointerList; p != nullptr; p = p->next)
            {
                auto f = fileOf (p->essenceFile);
                if (! f.existsAsFile()) return {};
                parts.push_back ({ f, (int) p->essenceChannel });
            }
            if (parts.empty()) return {};

            if (parts.size() == 1)
            {
                auto [file, ch] = parts.front();
                if (ch == 0) return file;
                std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (file));
                if (r != nullptr && r->numChannels == 1 && ch == 1) return file;
            }
            return combine (parts);
        }

        juce::File combine (const std::vector<std::pair<juce::File, int>>& parts)
        {
            juce::String key, name;
            for (auto& [f, ch] : parts)
            {
                key << f.getFullPathName() << "|" << ch << ";";
                if (name.isEmpty()) name = f.getFileNameWithoutExtension();
            }
            if (auto it = derived.find (key); it != derived.end()) return it->second;

            std::vector<std::unique_ptr<juce::AudioFormatReader>> readers;
            std::vector<std::pair<int, int>> map;
            double rate = 0;
            juce::int64 length = 0;
            int bits = 24;
            for (auto& [f, ch] : parts)
            {
                std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
                if (r == nullptr) return {};
                rate = rate > 0 ? rate : r->sampleRate;
                length = juce::jmax (length, r->lengthInSamples);
                bits = juce::jmax (bits, (int) r->bitsPerSample);
                const int idx = (int) readers.size();
                if (ch == 0) for (int c = 0; c < (int) r->numChannels; ++c) map.push_back ({ idx, c });
                else map.push_back ({ idx, juce::jlimit (0, (int) r->numChannels - 1, ch - 1) });
                readers.push_back (std::move (r));
            }

            const auto out = options.mediaFolder.getNonexistentChildFile (name + " (" + juce::String ((int) map.size()) + " ch)", ".wav", false);
            {
                std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (out);
                juce::WavAudioFormat wav;
                auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels ((int) map.size())
                                .withBitsPerSample (bits >= 32 ? 32 : 24);
                if (bits >= 32) opts = opts.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
                auto w = wav.createWriterFor (os, opts);
                if (w == nullptr) return {};
                const int block = 65536;
                juce::AudioBuffer<float> buf ((int) map.size(), block);
                std::vector<juce::AudioBuffer<float>> src;
                for (auto& r : readers) src.emplace_back ((int) r->numChannels, block);
                for (juce::int64 pos = 0; pos < length; pos += block)
                {
                    const int n = (int) juce::jmin ((juce::int64) block, length - pos);
                    for (size_t i = 0; i < readers.size(); ++i)
                    {
                        src[i].clear();
                        readers[i]->read (&src[i], 0, n, pos, true, true);
                    }
                    for (size_t c = 0; c < map.size(); ++c)
                        buf.copyFrom ((int) c, 0, src[(size_t) map[c].first], map[c].second, 0, n);
                    w->writeFromAudioSampleBuffer (buf, 0, n);
                }
            }
            ++report.combined;
            derived[key] = out;
            return out;
        }

        //==============================================================================
        void addTrack (aafiAudioTrack& at, te::TimePosition compositionStart)
        {
            auto tracks = te::getAudioTracks (*edit);
            auto track = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, tracks.getLast()), nullptr);
            if (track == nullptr) return;
            ++report.tracks;
            const auto name = str (at.name);
            track->setName (name.isNotEmpty() ? name : "AAF " + juce::String (at.number));

            if (at.mute) track->setMute (true);
            if (auto* vp = track->getVolumePlugin())
            {
                // An AAF track's level is what its louder side plays at (a mono track panned hard left
                // plays at its level on the left, as in Pro Tools, which exchanges stereo tracks as
                // hard-panned mono pairs). The session's pan law can boost or cut a panned track, so
                // the fader takes that out.
                double level = 1.0, pan = 0.0;
                if (at.gain != nullptr && (at.gain->flags & AAFI_AUDIO_GAIN_CONSTANT) && at.gain->pts_cnt > 0)
                    level = toDouble (at.gain->value[0], 1.0);
                if (at.pan != nullptr && (at.pan->flags & AAFI_AUDIO_GAIN_CONSTANT) && at.pan->pts_cnt > 0)
                    pan = juce::jlimit (-1.0, 1.0, toDouble (at.pan->value[0], 0.5) * 2.0 - 1.0);
                float l = 1.0f, r = 1.0f;
                te::getGainsFromVolumeFaderPositionAndPan (te::decibelsToVolumeFaderPosition (0.0f), (float) pan, vp->getPanLaw(), l, r);
                const double louder = juce::jmax (1.0e-6, (double) juce::jmax (l, r));
                if (std::abs (level / louder - 1.0) > 1.0e-9) vp->setVolumeDb ((float) gainToDb (level / louder));
                if (pan != 0.0) vp->setPan ((float) pan);
            }
            if (at.gain != nullptr && (at.gain->flags & AAFI_AUDIO_GAIN_VARIABLE))
                report.notes.addIfNotAlreadyThere ("Track volume automation was not imported (" + track->getName() + ")");

            for (auto* item = at.timelineItems; item != nullptr; item = item->next)
            {
                if (item->type == AAFI_TRANS)
                {
                    if (auto* t = static_cast<aafiTransition*> (item->data); t != nullptr && (t->flags & AAFI_TRANS_XFADE)) ++report.crossfades;
                    continue;
                }
                if (item->type != AAFI_AUDIO_CLIP) continue;
                if (auto* clip = aafi_timelineItemToAudioClip (item))
                    addClip (*track, at, *clip, compositionStart);
            }
        }

        /** Where a clip's missing media should be: its original path when that is a path on this
            computer, else in the media folder by name. The clip plays once the file is there. */
        juce::File offlineFileFor (aafiAudioClip& c, const juce::String& name) const
        {
            auto* ep = c.essencePointerList;
            if (ep != nullptr && ep->next == nullptr && ep->essenceFile != nullptr)
            {
                auto path = juce::URL::removeEscapeChars (str (ep->essenceFile->original_file_path));
                if (path.startsWithIgnoreCase ("file://")) path = path.substring (7);
                if (path.startsWithIgnoreCase ("localhost/")) path = path.substring (9);
                if (path.startsWithChar ('/') && ! path.substring (0, 4).containsChar (':'))     // not "/c:/..." (Windows)
                    return juce::File (path);
            }
            auto base = name.isNotEmpty() ? name : juce::String ("offline");
            for (auto* ext : { ".wav", ".wave", ".aif", ".aiff", ".aifc", ".mxf", ".mp3", ".bwf" })
                if (base.endsWithIgnoreCase (ext)) base = base.dropLastCharacters ((int) strlen (ext));
            return options.mediaFolder.getChildFile (juce::File::createLegalFileName (base) + ".wav");
        }

        void addClip (te::AudioTrack& track, aafiAudioTrack& at, aafiAudioClip& c, te::TimePosition compositionStart)
        {
            juce::String name;
            if (c.essencePointerList != nullptr && c.essencePointerList->essenceFile != nullptr)
                name = str (c.essencePointerList->essenceFile->unique_name);
            auto source = sources.count (&c) > 0 ? sources[&c] : juce::File();
            const bool offline = ! source.existsAsFile();
            if (offline) source = offlineFileFor (c, name);

            const double start = seconds (c.pos, at.edit_rate);
            const double length = seconds (c.len, at.edit_rate);
            const double offset = seconds (c.essence_offset, at.edit_rate);
            if (length <= 0.0) return;

            const te::ClipPosition pos { { compositionStart + te::TimeDuration::fromSeconds (start),
                                           compositionStart + te::TimeDuration::fromSeconds (start + length) },
                                         te::TimeDuration::fromSeconds (offset) };
            auto clip = track.insertWaveClip (name.isNotEmpty() ? name : source.getFileNameWithoutExtension(), source, pos, false);
            if (clip == nullptr) return;
            ++report.clips;
            if (offline) ++report.offline;

            if (c.mute) clip->setMuted (true);
            if (c.gain != nullptr && (c.gain->flags & AAFI_AUDIO_GAIN_CONSTANT) && c.gain->pts_cnt > 0)
                clip->setGainDB ((float) gainToDb (toDouble (c.gain->value[0], 1.0)));

            // gain automation (points over the clip, 0..1) -> the clip gain line (content seconds)
            if (c.automation != nullptr && c.automation->pts_cnt > 0)
            {
                std::vector<gainline::Point> pts;
                for (unsigned i = 0; i < c.automation->pts_cnt; ++i)
                    pts.push_back ({ offset + juce::jlimit (0.0, 1.0, toDouble (c.automation->time[i])) * length,
                                     gainToDb (toDouble (c.automation->value[i], 1.0)) });
                gainline::setPoints (*clip, pts);
                ++report.gainLines;
            }

            // the transition before the clip (fade in or crossfade into it) and after it (fade out or
            // crossfade out of it); LibAAF's getFadeIn/Out only return plain fades
            auto transitionAt = [] (aafiTimelineItem* t) -> aafiTransition*
            {
                return t != nullptr && t->type == AAFI_TRANS ? static_cast<aafiTransition*> (t->data) : nullptr;
            };
            auto* item = c.timelineItem;
            aafiTransition* fin = item != nullptr ? transitionAt (item->prev) : nullptr;
            aafiTransition* fout = item != nullptr ? transitionAt (item->next) : nullptr;
            if (fin != nullptr && (fin->flags & (AAFI_TRANS_FADE_IN | AAFI_TRANS_XFADE)) == 0) fin = nullptr;
            if (fout != nullptr && (fout->flags & (AAFI_TRANS_FADE_OUT | AAFI_TRANS_XFADE)) == 0) fout = nullptr;

            if (fin != nullptr)
            {
                const bool x = (fin->flags & AAFI_TRANS_XFADE) != 0;
                fades::setLength (*clip, true, te::TimeDuration::fromSeconds (juce::jmin (length, seconds (fin->len, at.edit_rate))));
                fades::setSpec (*clip, true, fadeShape (fin->flags, x));
                if (! x) ++report.fades;
            }
            if (fout != nullptr)
            {
                const bool x = (fout->flags & AAFI_TRANS_XFADE) != 0;
                fades::setLength (*clip, false, te::TimeDuration::fromSeconds (juce::jmin (length, seconds (fout->len, at.edit_rate))));
                fades::setSpec (*clip, false, fadeShape (fout->flags, x));
                if (! x) ++report.fades;
            }
        }

        void addMarkers (te::TimePosition compositionStart)
        {
            auto& mm = edit->getMarkerManager();
            for (auto* m = aafi->Markers; m != nullptr; m = m->next)
            {
                const auto t = compositionStart + te::TimeDuration::fromSeconds (seconds (m->start, m->edit_rate));
                const auto len = te::TimeDuration::fromSeconds (juce::jmax (0.0, seconds (m->length, m->edit_rate)));
                if (auto mk = mm.createMarker (-1, t, len, nullptr))
                {
                    auto label = str (m->name);
                    if (str (m->comment).isNotEmpty()) label << (label.isNotEmpty() ? ": " : "") << str (m->comment);
                    mk->setName (label.isNotEmpty() ? label : "Marker");
                    if (m->RGBColor[0] || m->RGBColor[1] || m->RGBColor[2])
                        mk->setColour (juce::Colour ((juce::uint8) (m->RGBColor[0] >> 8), (juce::uint8) (m->RGBColor[1] >> 8), (juce::uint8) (m->RGBColor[2] >> 8)));
                    ++report.markers;
                }
            }
        }

        /** Every clip's playable file, writing combined files where needed (background thread). */
        bool resolveSources (const std::function<bool (double)>& progress)
        {
            int total = 0, n = 0;
            for (auto* t = aafi->Audio->Tracks; t != nullptr; t = t->next)
                for (auto* i = t->timelineItems; i != nullptr; i = i->next) if (i->type == AAFI_AUDIO_CLIP) ++total;
            for (auto* t = aafi->Audio->Tracks; t != nullptr; t = t->next)
                for (auto* i = t->timelineItems; i != nullptr; i = i->next)
                    if (i->type == AAFI_AUDIO_CLIP)
                        if (auto* c = aafi_timelineItemToAudioClip (i))
                        {
                            sources[c] = sourceFor (*c);
                            if (progress && ! progress (0.4 + 0.5 * ++n / juce::jmax (1, total))) return false;
                        }
            return true;
        }

        void readTimecode()
        {
            if (aafi->Timecode == nullptr) return;
            const auto* tc = aafi->Timecode;
            // AAF timecode carries the nominal rate (30 for 29.97) and the drop flag; the real rate
            // is its edit rate (30000/1001 for 29.97, 30/1 for true 30 even with drop-frame labels).
            const double nominal = tc->fps > 0 ? (double) tc->fps : 25.0;
            const double real = toDouble (tc->edit_rate, nominal);
            report.rateIndex = tc::closestRate (real > 0.0 ? real : nominal, tc->drop != 0);
            const auto& r = tc::rate (report.rateIndex);
            report.startSeconds = tc::secondsFromFrames ((juce::int64) tc->start, r);
        }
    };

    void logToReport (struct aafLog*, void* ctxdata, int, int type, const char*, const char*, int, const char* msg, void* user)
    {
        juce::ignoreUnused (ctxdata);
        if (user == nullptr || msg == nullptr || type != VERB_ERROR) return;
        auto* r = static_cast<AafReport*> (user);
        const auto text = juce::String::fromUTF8 (msg).trim();
        // LibAAF quirks, not problems with the file: it reads a property definition's type (an ID in
        // Avid's files) as a reference, and reports the optional ContentStorage::EssenceData missing
        if (text.contains ("Could not retrieve TypeDefinition from dictionary") || text.contains ("PID_ContentStorage_EssenceData"))
            return;
        if (r->notes.size() < 20) r->notes.addIfNotAlreadyThere (text);
    }

    struct Loaded
    {
        AAF_Iface* aafi = nullptr;
        ~Loaded() { if (aafi != nullptr) aafi_release (&aafi); }
    };

    bool load (Loaded& l, const juce::File& file, const juce::File& search, AafReport& report)
    {
        l.aafi = aafi_alloc (nullptr);
        if (l.aafi == nullptr) { report.error = "out of memory"; return false; }
        aafi_set_debug (l.aafi, VERB_ERROR, 0, nullptr, logToReport, &report);
        aafi_set_option_int (l.aafi, "protools", PROTOOLS_ALL_OPT);     // Pro Tools' rendered fades become real fades
        const auto where = search != juce::File() ? search : file.getParentDirectory();
        aafi_set_option_str (l.aafi, "media_location", where.getFullPathName().toRawUTF8());
        if (aafi_load_file (l.aafi, file.getFullPathName().toRawUTF8()) != 0)
        {
            report.error = "not a readable AAF file";
            return false;
        }
        report.composition = str (l.aafi->compositionName);
        if (l.aafi->aafd != nullptr)
            report.producer = (str (l.aafi->aafd->Identification.CompanyName) + " " + str (l.aafi->aafd->Identification.ProductName)
                               + " " + str (l.aafi->aafd->Identification.ProductVersionString)).trim();
        if (l.aafi->Audio != nullptr) report.sampleRate = (double) l.aafi->Audio->samplerate;
        return true;
    }
}

//==============================================================================
juce::String AafReport::summary() const
{
    if (! ok) return "AAF not imported: " + error;
    juce::String s;
    s << tracks << " track" << (tracks == 1 ? "" : "s") << ", " << clips << " clip" << (clips == 1 ? "" : "s");
    if (fades > 0) s << ", " << fades << " fade" << (fades == 1 ? "" : "s");
    if (crossfades > 0) s << ", " << crossfades << " crossfade" << (crossfades == 1 ? "" : "s");
    if (gainLines > 0) s << ", " << gainLines << " clip gain line" << (gainLines == 1 ? "" : "s");
    if (markers > 0) s << ", " << markers << " marker" << (markers == 1 ? "" : "s");
    if (extracted > 0) s << "; " << extracted << " embedded file" << (extracted == 1 ? "" : "s") << " extracted";
    if (! missing.isEmpty()) s << "; " << missing.size() << " media file" << (missing.size() == 1 ? "" : "s") << " not found ("
                               << offline << " clip" << (offline == 1 ? "" : "s") << " offline)";
    return s;
}

AafReport inspectAaf (const juce::File& aafFile)
{
    AafReport r;
    Loaded l;
    if (! load (l, aafFile, {}, r)) return r;
    if (l.aafi->Audio != nullptr)
        for (auto* t = l.aafi->Audio->Tracks; t != nullptr; t = t->next)
        {
            ++r.tracks;
            for (auto* i = t->timelineItems; i != nullptr; i = i->next) if (i->type == AAFI_AUDIO_CLIP) ++r.clips;
        }
    for (auto* m = l.aafi->Markers; m != nullptr; m = m->next) ++r.markers;
    AafOptions none;
    Session (l.aafi, none, r, aafFile).readTimecode();
    r.ok = true;
    return r;
}

//==============================================================================
struct AafImporter::Impl
{
    juce::File file;
    AafOptions options;
    AafReport report;
    Loaded loaded;
    std::unique_ptr<Session> session;
    bool prepared = false;
};

AafImporter::AafImporter (const juce::File& aafFile, const AafOptions& o) : impl (std::make_unique<Impl>())
{
    impl->file = aafFile;
    impl->options = o;
    if (impl->options.mediaFolder == juce::File())
        impl->options.mediaFolder = aafFile.getSiblingFile (aafFile.getFileNameWithoutExtension() + " Media");
}

AafImporter::~AafImporter() = default;

const AafReport& AafImporter::getReport() const { return impl->report; }

bool AafImporter::prepare (std::function<bool (double)> progress)
{
    auto& r = impl->report;
    if (! load (impl->loaded, impl->file, impl->options.searchFolder, r)) return false;
    auto* aafi = impl->loaded.aafi;
    if (aafi->Audio == nullptr || aafi->Audio->Tracks == nullptr) { r.error = "it has no audio"; return false; }
    impl->session = std::make_unique<Session> (aafi, impl->options, r, impl->file);
    impl->session->readTimecode();
    if (progress && ! progress (0.05)) { r.error = "cancelled"; return false; }
    impl->session->prepareMedia();
    if (progress && ! progress (0.4)) { r.error = "cancelled"; return false; }
    if (! impl->session->resolveSources (progress)) { r.error = "cancelled"; return false; }
    impl->prepared = true;
    return true;
}

AafReport AafImporter::apply (te::Edit& edit)
{
    auto& report = impl->report;
    if (! impl->prepared) { if (report.error.isEmpty()) report.error = "not read yet"; return report; }
    auto* aafi = impl->loaded.aafi;
    auto& s = *impl->session;
    const auto& opts = impl->options;
    s.edit = &edit;

    for (auto* t = aafi->Audio->Tracks; t != nullptr; t = t->next)
        s.addTrack (*t, opts.at);
    s.addMarkers (opts.at);

    if (opts.takeTimecode && report.rateIndex >= 0)
    {
        tc::setRate (edit, report.rateIndex, &edit.getUndoManager());
        tc::setStart (edit, report.startSeconds - opts.at.inSeconds(), &edit.getUndoManager());
    }

    // the picture, when it is linked and found
    if (aafi->Video != nullptr && aafi->Video->Tracks != nullptr)
        for (auto* item = aafi->Video->Tracks->timelineItems; item != nullptr; item = item->next)
            if (item->type == AAFI_VIDEO_CLIP)
                if (auto* vc = static_cast<aafiVideoClip*> (item->data); vc != nullptr && vc->Essence != nullptr && vc->Essence->usable_file_path != nullptr)
                {
                    juce::File f (str (vc->Essence->usable_file_path));
                    if (f.existsAsFile() && ! video::SessionVideo::get (edit).isValid())
                    {
                        video::SessionVideo sv;
                        sv.file = f;
                        sv.start = opts.at.inSeconds() + seconds (vc->pos, aafi->Video->Tracks->edit_rate)
                                   - seconds (vc->essence_offset, aafi->Video->Tracks->edit_rate);
                        video::SessionVideo::set (edit, sv);
                        report.video = f;
                    }
                    break;
                }

    s.edit = nullptr;
    report.ok = true;
    return report;
}

AafReport importAaf (te::Edit& edit, const juce::File& aafFile, const AafOptions& options, std::function<bool (double)> progress)
{
    AafImporter imp (aafFile, options);
    if (! imp.prepare (progress)) return imp.getReport();
    return imp.apply (edit);
}
}
