#include "OmfImport.h"
#include "Omf.h"
#include "ExchangeMedia.h"
#include "../model/ClipFades.h"
#include "../model/FadeSpec.h"
#include "../model/GainLine.h"
#include "../model/Timecode.h"
#include <optional>

namespace tonkori::exchange
{
namespace
{
    using omf::u32;

    double gainToDb (double g) { return g > 1.0e-7 ? 20.0 * std::log10 (g) : -144.0; }

    /** OMF's fade types: 1 linear amplitude, 2 linear power, 3 linear dB. */
    FadeSpec fadeSpecFor (juce::int64 type)
    {
        switch (type)
        {
            case 2:  return FadeSpec::fromString ("equalPower");
            case 3:  return FadeSpec::fromString ("dBLinear -60");
            default: return FadeSpec::fromString ("linear");
        }
    }

    struct Clip
    {
        double start = 0, length = 0, offset = 0;      // seconds: in the composition, into the media
        u32 file = 0;                                   // the file source mob it plays (0: none found)
        int channel = 0;                                // a multichannel file's channel (1-based); 0: all of it
        juce::String name;
        double gain = 1.0;
        std::vector<std::pair<double, double>> line;    // (0..1 over the clip, amplitude)
        double fadeIn = 0, fadeOut = 0;
        FadeSpec inSpec = FadeSpec::fromString ("linear"), outSpec = FadeSpec::fromString ("linear");
        bool hasFadeIn = false, hasFadeOut = false;     // set by the clip itself or a transition
        bool muted = false;
        juce::File source;                              // worked out when preparing
    };

    struct Track
    {
        juce::String name;
        double level = 1.0, pan = 0.0;                  // track gain and pan effects (pan -1..1)
        bool panned = false;
        std::vector<Clip> clips;
    };

    struct MediaFile                                    // a file source mob
    {
        juce::String name;                              // the mob's name (usually the file's)
        juce::StringArray locators;
        u32 data = 0, descriptor = 0;                   // its media data object when embedded
        juce::String dataClass;                         // "WAVE", "AIFC"
        int slots = 1;
        juce::File file;                                // where it is, found or extracted
        juce::String original;                          // a locator path, for an offline clip
    };

    /** A Rational DataValue (constant or control point value) as a number. */
    double rationalValue (const omf::File& f, const juce::MemoryBlock& b, double fallback)
    {
        if (b.getSize() != 8) return fallback;
        const auto* p = static_cast<const char*> (b.getData());
        const auto num = f.integerFrom (juce::MemoryBlock (p, 4), false), den = f.integerFrom (juce::MemoryBlock (p + 4, 4), false);
        return den != 0 ? (double) num / (double) den : fallback;
    }

    //==============================================================================
    struct Reader
    {
        const omf::File& f;
        AafReport& report;
        std::map<omf::Uid, u32> mobs, mediaData;
        std::map<u32, MediaFile> files;
        std::vector<Track> tracks;
        std::map<juce::String, int> skipped;          // what wasn't understood -> how many
        int pictureTracks = 0, clipPans = 0, otherEffects = 0;
        double defaultFade = 0;
        FadeSpec defaultFadeSpec;

        Reader (const omf::File& file, AafReport& r) : f (file), report (r) {}

        bool read()
        {
            const auto head = f.header();
            for (auto m : f.refs (head, "OMFI:HEAD:Mobs"))
                if (auto id = f.uid (m, "OMFI:MOBJ:MobID"); ! id.isNull()) mobs.emplace (id, m);
            for (auto d : f.refs (head, "OMFI:HEAD:MediaData"))
                if (auto id = f.uid (d, "OMFI:MDAT:MobID"); ! id.isNull()) mediaData.emplace (id, d);
            if (mobs.empty() || mediaData.empty())
                for (auto& [id, o] : f.container().getObjects())      // indexes missing: look at every object
                {
                    if (f.has (id, "OMFI:MDAT:MobID")) mediaData.emplace (f.uid (id, "OMFI:MDAT:MobID"), id);
                    else if (f.has (id, "OMFI:MOBJ:MobID")) mobs.emplace (f.uid (id, "OMFI:MOBJ:MobID"), id);
                }

            // the composition: the primary one, else the one with the most tracks
            u32 comp = 0;
            for (auto m : f.refs (head, "OMFI:HEAD:PrimaryMobs"))
                if (f.classOf (m) == "CMOB") { comp = m; break; }
            if (comp == 0)
            {
                size_t most = 0;
                for (auto& [id, m] : mobs)
                    if (f.classOf (m) == "CMOB")
                        if (const auto n = f.refs (m, "OMFI:MOBJ:Slots").size(); comp == 0 || n > most) { comp = m; most = n; }
            }
            if (comp == 0) { report.error = "it has no composition"; return false; }
            report.composition = f.string (comp, "OMFI:MOBJ:Name");

            const auto ids = f.refs (head, "OMFI:HEAD:IdentificationList");
            if (! ids.empty())
                report.producer = (f.string (ids.front(), "OMFI:IDNT:CompanyName") + " " + f.string (ids.front(), "OMFI:IDNT:ProductName")
                                   + " " + f.string (ids.front(), "OMFI:IDNT:ProductVersionString")).trim();

            // the composition's default fade, for clips without fades of their own
            if (f.has (comp, "OMFI:CMOB:DefFadeLength") && f.integer (comp, "OMFI:CMOB:DefFadeType") > 0)
            {
                const auto unit = f.rational (comp, "OMFI:CMOB:DefFadeEditUnit").value (0);
                if (unit > 0)
                {
                    defaultFade = (double) f.integer (comp, "OMFI:CMOB:DefFadeLength") / unit;
                    defaultFadeSpec = fadeSpecFor (f.integer (comp, "OMFI:CMOB:DefFadeType"));
                }
            }

            int n = 0;
            for (auto slot : f.refs (comp, "OMFI:MOBJ:Slots"))
            {
                ++n;
                const auto rate = f.rational (slot, "OMFI:MSLT:EditRate").value (0);
                const auto seg = f.ref (slot, "OMFI:MSLT:Segment");
                if (rate <= 0 || seg == 0) continue;
                const auto kind = f.dataKind (seg);
                const auto desc = f.ref (slot, "OMFI:MSLT:TrackDesc");
                const auto name = desc != 0 ? f.string (desc, "OMFI:TRKD:TrackName") : juce::String();
                if (kind == "omfi:data:Timecode") readTimecode (seg, rate);
                else if (kind == "omfi:data:Sound" || kind == "omfi:data:StereoSound") readTrack (seg, rate, name.isNotEmpty() ? name : "OMF " + juce::String (n));
                else if (kind.containsIgnoreCase ("Picture")) ++pictureTracks;
            }

            // stereo tracks exchanged as ".L"/".R" mono pairs (Pro Tools' convention): left and right
            for (size_t i = 0; i + 1 < tracks.size(); ++i)
            {
                auto& a = tracks[i];
                auto& b = tracks[i + 1];
                if (! a.panned && ! b.panned && a.name.endsWith (".L") && b.name == a.name.dropLastCharacters (2) + ".R")
                {
                    a.pan = -1.0; b.pan = 1.0;
                    a.panned = b.panned = true;
                    ++i;
                }
            }

            if (pictureTracks > 0) report.notes.add (juce::String (pictureTracks) + " picture track" + (pictureTracks == 1 ? " was" : "s were") + " not imported");
            if (clipPans > 0) report.notes.add (juce::String (clipPans) + " clip pan effect" + (clipPans == 1 ? " was" : "s were") + " not imported");
            if (otherEffects > 0) report.notes.add (juce::String (otherEffects) + " effect" + (otherEffects == 1 ? "" : "s") + " Tonkori doesn't know played without the effect");
            for (auto& [what, count] : skipped) report.notes.add (juce::String (count) + " " + what + " component" + (count == 1 ? "" : "s") + " not understood");
            return true;
        }

        //==============================================================================
        void readTimecode (u32 seg, double rate)
        {
            juce::int64 position = 0;
            u32 tccp = 0;
            if (f.classOf (seg) == "TCCP") tccp = seg;
            else if (f.classOf (seg) == "SEQU")
                for (auto c : f.refs (seg, "OMFI:SEQU:Components"))
                {
                    if (f.classOf (c) == "TCCP") { tccp = c; break; }
                    position += f.integer (c, "OMFI:CPNT:Length");
                }
            if (tccp == 0 || report.rateIndex >= 0) return;
            const auto fps = (double) f.integer (tccp, "OMFI:TCCP:FPS", 25);
            const bool drop = f.integer (tccp, "OMFI:TCCP:Drop") != 0;
            // the slot's rate is the real one (29.97 as 2997/100 or 30000/1001); the FPS is nominal
            const double real = rate >= 20.0 && rate <= 121.0 ? rate : (drop ? fps * 1000.0 / 1001.0 : fps);
            report.rateIndex = tc::closestRate (real, drop);
            const auto& r = tc::rate (report.rateIndex);
            report.startSeconds = tc::secondsFromFrames (f.integer (tccp, "OMFI:TCCP:Start") - position, r);
        }

        //==============================================================================
        struct Transition { juce::int64 length; int prev, next; };

        void readTrack (u32 seg, double rate, const juce::String& name)
        {
            Track t;
            t.name = name;

            // track gain and pan effects around the sequence
            for (int guard = 0; guard < 8 && f.classOf (seg) == "EFFE"; ++guard)
            {
                const auto id = f.effectId (seg);
                const auto [input, level] = effectSlots (seg);
                if (input == 0) break;
                if (id == "omfi:effect:MonoAudioGain" || id == "omfi:effect:StereoAudioGain")
                    t.level *= constantOf (level, 1.0);
                else if (id == "omfi:effect:MonoAudioPan")
                {
                    t.pan = juce::jlimit (-1.0, 1.0, constantOf (level, 0.5) * 2.0 - 1.0);
                    t.panned = true;
                }
                else ++otherEffects;
                seg = input;
            }

            std::vector<u32> parts;
            if (f.classOf (seg) == "SEQU") parts = f.refs (seg, "OMFI:SEQU:Components");
            else parts.push_back (seg);

            juce::int64 cursor = 0;
            int previous = -1;                       // the clip the last component made, if it made one
            int pending = -1;                        // a transition waiting for what follows it
            std::vector<Transition> transitions;

            for (auto c : parts)
            {
                const auto cls = f.classOf (c);
                const auto len = juce::jmax ((juce::int64) 0, f.integer (c, "OMFI:CPNT:Length"));
                if (cls == "TRAN")
                {
                    cursor -= len;
                    transitions.push_back ({ len, previous, -1 });
                    pending = (int) transitions.size() - 1;
                    continue;
                }
                std::optional<Clip> clip;
                if (cls != "FILL") clip = evaluate (c, rate, {}, 0);
                if (clip)
                {
                    clip->start = (double) cursor / rate;
                    clip->length = (double) len / rate;
                    if (clip->length > 0)
                    {
                        t.clips.push_back (std::move (*clip));
                        if (pending >= 0) transitions[(size_t) pending].next = (int) t.clips.size() - 1;
                        previous = (int) t.clips.size() - 1;
                    }
                    else previous = -1;
                }
                else previous = -1;
                pending = -1;
                cursor += len;
            }

            // transitions: crossfades between two clips, fades in from and out to silence
            for (auto& tr : transitions)
            {
                const double len = (double) tr.length / rate;
                if (len <= 0) continue;
                if (tr.prev >= 0)
                {
                    auto& a = t.clips[(size_t) tr.prev];
                    a.fadeOut = juce::jmin (a.length, len); a.outSpec = FadeSpec::fromString ("linear"); a.hasFadeOut = true;
                }
                if (tr.next >= 0)
                {
                    auto& b = t.clips[(size_t) tr.next];
                    b.fadeIn = juce::jmin (b.length, len); b.inSpec = FadeSpec::fromString ("linear"); b.hasFadeIn = true;
                }
                if (tr.prev >= 0 && tr.next >= 0) ++report.crossfades;
                else if (tr.prev >= 0 || tr.next >= 0) ++report.fades;
            }
            for (auto& c : t.clips)
            {
                if (! c.hasFadeIn && defaultFade > 0) { c.fadeIn = juce::jmin (c.length * 0.5, defaultFade); c.inSpec = defaultFadeSpec; }
                if (! c.hasFadeOut && defaultFade > 0) { c.fadeOut = juce::jmin (c.length * 0.5, defaultFade); c.outSpec = defaultFadeSpec; }
            }
            tracks.push_back (std::move (t));
        }

        /** An effect's input (ArgID -1) and level (ArgID 1) slots' values. */
        std::pair<u32, u32> effectSlots (u32 effect) const
        {
            u32 input = 0, level = 0;
            for (auto s : f.refs (effect, "OMFI:EFFE:EffectSlots"))
            {
                const auto arg = f.integer (s, "OMFI:ESLT:ArgID");
                if (arg == -1) input = f.ref (s, "OMFI:ESLT:ArgValue");
                else if (arg == 1) level = f.ref (s, "OMFI:ESLT:ArgValue");
            }
            return { input, level };
        }

        double constantOf (u32 value, double fallback) const
        {
            if (value == 0) return fallback;
            if (f.classOf (value) == "CVAL") return rationalValue (f, f.data (value, "OMFI:CVAL:Value", 64), fallback);
            if (f.classOf (value) == "VVAL")
            {
                const auto pts = f.refs (value, "OMFI:VVAL:PointList");
                if (! pts.empty()) return rationalValue (f, f.data (pts.front(), "OMFI:CTLP:Value", 64), fallback);
            }
            return fallback;
        }

        //==============================================================================
        struct Scope { std::vector<u32> slots; int current; };

        /** What a segment plays: one clip (with its gain and mute), or nothing. */
        std::optional<Clip> evaluate (u32 seg, double rate, std::vector<Scope> scopes, int depth)
        {
            if (seg == 0 || depth > 16) return std::nullopt;
            const auto cls = f.classOf (seg);
            if (cls == "SCLP") return sourceClip (seg, rate);
            if (cls == "FILL") return std::nullopt;
            if (cls == "NEST")
            {
                const auto slots = f.refs (seg, "OMFI:NEST:Slots");
                if (slots.empty()) return std::nullopt;
                scopes.push_back ({ slots, (int) slots.size() - 1 });
                return evaluate (slots.back(), rate, scopes, depth + 1);        // the last slot gives the result
            }
            if (cls == "SREF")
            {
                const auto up = (size_t) juce::jmax ((juce::int64) 0, f.integer (seg, "OMFI:SREF:RelativeScope"));
                const auto back = (int) f.integer (seg, "OMFI:SREF:RelativeSlot");
                if (up >= scopes.size()) return std::nullopt;
                scopes.resize (scopes.size() - up);
                auto& s = scopes.back();
                const int target = s.current - back;
                if (target < 0 || target >= (int) s.slots.size()) return std::nullopt;
                s.current = target;
                return evaluate (s.slots[(size_t) target], rate, scopes, depth + 1);
            }
            if (cls == "EFFE")
            {
                const auto id = f.effectId (seg);
                const auto [input, level] = effectSlots (seg);
                auto r = evaluate (input, rate, scopes, depth + 1);
                if (! r) return r;
                if (id == "omfi:effect:MonoAudioGain" || id == "omfi:effect:StereoAudioGain")
                {
                    if (f.classOf (level) == "VVAL")
                    {
                        std::vector<std::pair<double, double>> pts;
                        for (auto p : f.refs (level, "OMFI:VVAL:PointList"))
                            pts.push_back ({ juce::jlimit (0.0, 1.0, f.rational (p, "OMFI:CTLP:Time").value (0)),
                                             juce::jmax (0.0, rationalValue (f, f.data (p, "OMFI:CTLP:Value", 64), 1.0)) });
                        std::sort (pts.begin(), pts.end());
                        if (r->line.empty()) r->line = pts;
                        else r->gain *= pts.empty() ? 1.0 : pts.front().second;
                    }
                    else r->gain *= juce::jmax (0.0, constantOf (level, 1.0));
                }
                else if (id == "omfi:effect:MonoAudioPan") ++clipPans;
                else ++otherEffects;
                return r;
            }
            if (cls == "SLCT")
            {
                const auto selected = f.ref (seg, "OMFI:SLCT:Selected");
                const auto alternates = f.refs (seg, "OMFI:SLCT:Alternates");
                if (f.classOf (selected) == "FILL" && ! alternates.empty())    // Media Composer's muted clip
                {
                    auto r = evaluate (alternates.front(), rate, scopes, depth + 1);
                    if (r) r->muted = true;
                    return r;
                }
                return evaluate (selected, rate, scopes, depth + 1);
            }
            if (cls == "MGRP")
            {
                const auto choices = f.refs (seg, "OMFI:MGRP:Choices");
                return choices.empty() ? std::nullopt : evaluate (choices.front(), rate, scopes, depth + 1);
            }
            ++skipped[cls.isNotEmpty() ? cls : juce::String ("unknown")];
            return std::nullopt;
        }

        /** A mob slot by its track ID (else by position). */
        u32 slotOf (u32 mob, u32 trackId) const
        {
            const auto slots = f.refs (mob, "OMFI:MOBJ:Slots");
            for (auto s : slots)
                if (auto d = f.ref (s, "OMFI:MSLT:TrackDesc"); d != 0 && (u32) f.integer (d, "OMFI:TRKD:TrackID") == trackId) return s;
            if (slots.size() == 1) return slots.front();
            return trackId >= 1 && trackId <= slots.size() ? slots[trackId - 1] : 0;
        }

        static bool isAudioDescriptor (const juce::String& cls) { return cls == "WAVD" || cls == "AIFD"; }

        /** A source clip, followed through master and source mobs to the media file it plays. */
        Clip sourceClip (u32 sclp, double rate)
        {
            Clip c;
            if (f.has (sclp, "OMFI:SCLP:FadeInLength") && f.integer (sclp, "OMFI:SCLP:FadeInType", 1) != 0)
            {
                c.fadeIn = (double) f.integer (sclp, "OMFI:SCLP:FadeInLength") / rate;
                c.inSpec = fadeSpecFor (f.integer (sclp, "OMFI:SCLP:FadeInType", 1));
                c.hasFadeIn = c.fadeIn > 0;
                if (c.hasFadeIn) ++report.fades;
            }
            if (f.has (sclp, "OMFI:SCLP:FadeOutLength") && f.integer (sclp, "OMFI:SCLP:FadeOutType", 1) != 0)
            {
                c.fadeOut = (double) f.integer (sclp, "OMFI:SCLP:FadeOutLength") / rate;
                c.outSpec = fadeSpecFor (f.integer (sclp, "OMFI:SCLP:FadeOutType", 1));
                c.hasFadeOut = c.fadeOut > 0;
                if (c.hasFadeOut) ++report.fades;
            }

            auto source = f.uid (sclp, "OMFI:SCLP:SourceID");
            auto trackId = (u32) f.integer (sclp, "OMFI:SCLP:SourceTrackID");
            double position = (double) f.integer (sclp, "OMFI:SCLP:StartTime") / rate;   // seconds into the referenced slot

            for (int hop = 0; hop < 12 && ! source.isNull(); ++hop)
            {
                const auto it = mobs.find (source);
                if (it == mobs.end()) break;
                const auto mob = it->second;
                const auto mobClass = f.classOf (mob);
                const auto mobName = f.string (mob, "OMFI:MOBJ:Name");
                if (mobClass == "MMOB" && c.name.isEmpty()) c.name = mobName;
                const auto slot = slotOf (mob, trackId);
                if (slot == 0) break;
                const auto slotRate = f.rational (slot, "OMFI:MSLT:EditRate").value (0);
                if (slotRate <= 0) break;
                const auto desc = f.ref (slot, "OMFI:MSLT:TrackDesc");
                if (desc != 0) position += (double) f.integer (desc, "OMFI:TRKD:Origin") / slotRate;

                if (mobClass == "SMOB")
                {
                    const auto media = f.ref (mob, "OMFI:SMOB:MediaDescription");
                    if (isAudioDescriptor (f.classOf (media)))
                    {
                        c.file = mob;
                        c.offset = position;
                        const auto slots = f.refs (mob, "OMFI:MOBJ:Slots").size();
                        if (slots > 1 && desc != 0) c.channel = (int) juce::jmax ((juce::int64) 1, f.integer (desc, "OMFI:TRKD:PhysicalTrack", trackId));
                        if (c.name.isEmpty()) c.name = mobName.upToLastOccurrenceOf (".", false, false).isNotEmpty() ? mobName.upToLastOccurrenceOf (".", false, false) : mobName;
                        noteFile (mob, media, (int) slots);
                        return c;
                    }
                }

                // further down: the source clip under this position in the slot's segment
                auto seg = f.ref (slot, "OMFI:MSLT:Segment");
                if (f.classOf (seg) == "SEQU")
                {
                    double at = 0;
                    u32 found = 0;
                    for (auto part : f.refs (seg, "OMFI:SEQU:Components"))
                    {
                        const auto len = (double) f.integer (part, "OMFI:CPNT:Length") / slotRate;
                        if (f.classOf (part) == "TRAN") { at -= len; continue; }
                        if (position >= at - 1.0e-9 && position < at + len) { found = part; position -= at; break; }
                        at += len;
                    }
                    seg = found;
                }
                if (f.classOf (seg) != "SCLP") break;
                source = f.uid (seg, "OMFI:SCLP:SourceID");
                trackId = (u32) f.integer (seg, "OMFI:SCLP:SourceTrackID");
                position += (double) f.integer (seg, "OMFI:SCLP:StartTime") / slotRate;
            }
            return c;                                    // no media found: placed offline
        }

        void noteFile (u32 mob, u32 descriptor, int slots)
        {
            auto [it, isNew] = files.try_emplace (mob);
            if (! isNew) return;
            auto& m = it->second;
            m.name = f.string (mob, "OMFI:MOBJ:Name");
            m.descriptor = descriptor;
            m.slots = slots;
            if (auto d = mediaData.find (f.uid (mob, "OMFI:MOBJ:MobID")); d != mediaData.end())
            {
                m.data = d->second;
                m.dataClass = f.classOf (d->second);
            }
            if (report.sampleRate <= 0) report.sampleRate = f.rational (descriptor, "OMFI:MDFL:SampleRate").value (0);
            for (auto loc : f.refs (descriptor, "OMFI:MDES:Locator"))
            {
                const auto cls = f.classOf (loc);
                juce::String path;
                if (cls == "UNXL") path = f.string (loc, "OMFI:UNXL:PathName");
                else if (cls == "DOSL") path = f.string (loc, "OMFI:DOSL:PathName");
                else if (cls == "WINL") path = f.string (loc, "OMFI:WINL:PathName");
                else if (cls == "NETL") path = f.string (loc, "OMFI:NETL:URLString");
                else if (cls == "TXTL") path = f.string (loc, "OMFI:TXTL:Name");
                else if (cls == "MACL")
                {
                    path = f.string (loc, "OMFI:MACL:FileName");
                    if (const auto vol = f.string (loc, "OMFI:MACL:VName"); vol.isNotEmpty()) m.locators.addIfNotAlreadyThere ("/Volumes/" + vol + "/" + path);
                }
                if (path.isNotEmpty()) m.locators.addIfNotAlreadyThere (path);
            }
            if (m.locators.size() > 0) m.original = m.locators[0];
        }
    };
}

//==============================================================================
struct OmfImporter::Impl
{
    juce::File file;
    AafOptions options;
    AafReport report;
    omf::File omfFile;
    std::unique_ptr<Reader> reader;
    juce::AudioFormatManager formats;
    std::map<juce::String, juce::File> derived;
    bool prepared = false;

    bool open()
    {
        report.format = "OMF";
        if (! omfFile.open (file)) { report.error = omfFile.getError(); return false; }
        reader = std::make_unique<Reader> (omfFile, report);
        return reader->read();
    }

    /** Embedded media to files; linked media looked for. */
    bool prepareMedia (const std::function<bool (double)>& progress)
    {
        const auto omfDir = file.getParentDirectory();
        bento::u64 total = 1, done = 0;
        for (auto& [mob, m] : reader->files)
            if (m.data != 0)
                if (auto* v = omfFile.value (m.data, m.dataClass == "AIFC" ? "OMFI:AIFC:AudioData" : "OMFI:WAVE:AudioData")) total += v->size();

        for (auto& [mob, m] : reader->files)
        {
            if (m.data != 0)
            {
                const bool aifc = m.dataClass == "AIFC";
                const auto* v = omfFile.value (m.data, aifc ? "OMFI:AIFC:AudioData" : "OMFI:WAVE:AudioData");
                if (v != nullptr && v->size() > 0)
                {
                    options.mediaFolder.createDirectory();
                    auto base = juce::File::createLegalFileName (m.name.isNotEmpty() ? m.name : juce::String ("Audio"));
                    for (auto* ext : { ".wav", ".wave", ".aif", ".aiff", ".aifc" })
                        if (base.endsWithIgnoreCase (ext)) base = base.dropLastCharacters ((int) strlen (ext));
                    const auto out = options.mediaFolder.getNonexistentChildFile (base, aifc ? ".aif" : ".wav", false);
                    bool ok = false;
                    {
                        juce::FileOutputStream os (out);
                        if (os.openedOk())
                        {
                            ok = writeMedia (*v, m, aifc, os, [&] (double x)
                            {
                                return ! progress || progress (0.15 + 0.65 * ((double) done + x * (double) v->size()) / (double) total);
                            });
                        }
                    }
                    done += v->size();
                    if (ok) { m.file = out; ++report.extracted; }
                    else
                    {
                        out.deleteFile();
                        if (progress && ! progress (0.15)) return false;
                        report.notes.addIfNotAlreadyThere ("Couldn't extract the embedded media \"" + m.name + "\"");
                    }
                    continue;
                }
            }

            // linked: its locators, then by name in the OMF's folder and the folder chosen
            for (auto& path : m.locators)
            {
                auto p = juce::URL::removeEscapeChars (path).replaceCharacter ('\\', '/');
                if (p.startsWithIgnoreCase ("file://")) p = p.substring (7);
                if (p.startsWithChar ('/') && juce::File (p).existsAsFile()) { m.file = juce::File (p); break; }
                if (! p.startsWithChar ('/') && ! p.containsChar (':') && omfDir.getChildFile (p).existsAsFile()) { m.file = omfDir.getChildFile (p); break; }
            }
            if (! m.file.existsAsFile())
            {
                juce::StringArray names;
                for (auto& path : m.locators)
                    names.addIfNotAlreadyThere (path.replaceCharacter ('\\', '/').replaceCharacter (':', '/').fromLastOccurrenceOf ("/", false, false));
                names.addIfNotAlreadyThere (m.name);
                names.removeEmptyStrings();
                m.file = media::findAny (names, { omfDir, options.searchFolder });
            }
            if (! m.file.existsAsFile())
            {
                m.file = juce::File();
                report.missing.addIfNotAlreadyThere (m.original.isNotEmpty() ? m.original : m.name);
            }
        }
        return true;
    }

    /** Embedded media as a file: as stored when it is a whole WAV or AIFF-C file, else the
        descriptor's header (Summary) with the data's size, then the samples. */
    bool writeMedia (const bento::Value& v, const MediaFile& m, bool aifc, juce::OutputStream& os, const std::function<bool (double)>& progress)
    {
        juce::MemoryBlock first (4);
        {
            bento::Value head = v;
            bento::u64 n = 0;
            std::vector<bento::Segment> segs;
            for (auto s : v.segments) { if (n >= 4) break; s.length = (bento::u32) std::min<bento::u64> (s.length, 4 - n); n += s.length; segs.push_back (s); }
            head.segments = segs;
            first = omfFile.container().read (head, 4);
        }
        const bool whole = first.getSize() == 4 && std::memcmp (first.getData(), aifc ? "FORM" : "RIFF", 4) == 0;
        if (! whole && ! aifc)
        {
            // a WAV header from the summary's fmt chunk, then the samples
            const auto summary = omfFile.data (m.descriptor, "OMFI:WAVD:Summary", 1 << 16);
            const auto* s = static_cast<const char*> (summary.getData());
            juce::MemoryBlock fmt;
            for (size_t at = 12; at + 8 <= summary.getSize(); )
            {
                const auto len = (size_t) ((uint8_t) s[at + 4] | ((uint8_t) s[at + 5] << 8) | ((uint8_t) s[at + 6] << 16) | ((uint32_t) (uint8_t) s[at + 7] << 24));
                if (std::memcmp (s + at, "fmt ", 4) == 0 && at + 8 + len <= summary.getSize()) { fmt.append (s + at, 8 + len); break; }
                at += 8 + len + (len & 1);
            }
            if (fmt.getSize() == 0) return false;
            const auto data = (juce::uint32) v.size();
            os.write ("RIFF", 4);
            os.writeInt ((int) (4 + fmt.getSize() + 8 + data + (data & 1)));
            os.write ("WAVE", 4);
            os.write (fmt.getData(), fmt.getSize());
            os.write ("data", 4);
            os.writeInt ((int) data);
            if (! omfFile.container().copy (v, os, progress)) return false;
            if (data & 1) os.writeByte (0);
            return true;
        }
        if (! whole) return false;                               // headerless AIFC: not supported
        return omfFile.container().copy (v, os, progress);
    }

    /** The file each clip plays: its media file, or one channel of it written out. */
    void resolveSources()
    {
        for (auto& t : reader->tracks)
            for (auto& c : t.clips)
            {
                auto it = reader->files.find (c.file);
                if (it == reader->files.end() || ! it->second.file.existsAsFile()) continue;
                const auto file = it->second.file;
                if (c.channel <= 0) { c.source = file; continue; }
                std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (file));
                if (r == nullptr) continue;
                if (r->numChannels <= 1) { c.source = file; continue; }
                c.source = media::combine ({ { file, c.channel } }, formats, options.mediaFolder, derived, report.combined);
            }
    }

    juce::File offlineFor (const Clip& c) const
    {
        auto it = reader->files.find (c.file);
        const auto original = it != reader->files.end() ? it->second.original : juce::String();
        const auto name = it != reader->files.end() ? it->second.name : c.name;
        return media::offlineFile (original, name, options.mediaFolder);
    }

    void addTrack (te::Edit& edit, const Track& t)
    {
        auto tracks = te::getAudioTracks (edit);
        auto track = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, tracks.getLast()), nullptr);
        if (track == nullptr) return;
        ++report.tracks;
        track->setName (t.name);

        if (auto* vp = track->getVolumePlugin())
        {
            // a track's level is what its louder side plays at, so the fader takes out the pan law's boost
            const double pan = t.panned ? t.pan : 0.0;
            float l = 1.0f, r = 1.0f;
            te::getGainsFromVolumeFaderPositionAndPan (te::decibelsToVolumeFaderPosition (0.0f), (float) pan, vp->getPanLaw(), l, r);
            const double louder = juce::jmax (1.0e-6, (double) juce::jmax (l, r));
            if (std::abs (t.level / louder - 1.0) > 1.0e-9) vp->setVolumeDb ((float) gainToDb (t.level / louder));
            if (pan != 0.0) vp->setPan ((float) pan);
        }

        for (auto& c : t.clips)
        {
            auto source = c.source;
            const bool offline = ! source.existsAsFile();
            if (offline) source = offlineFor (c);
            const te::ClipPosition pos { { options.at + te::TimeDuration::fromSeconds (c.start),
                                           options.at + te::TimeDuration::fromSeconds (c.start + c.length) },
                                         te::TimeDuration::fromSeconds (juce::jmax (0.0, c.offset)) };
            auto clip = track->insertWaveClip (c.name.isNotEmpty() ? c.name : source.getFileNameWithoutExtension(), source, pos, false);
            if (clip == nullptr) continue;
            ++report.clips;
            if (offline) ++report.offline;
            if (c.muted) clip->setMuted (true);
            if (std::abs (c.gain - 1.0) > 1.0e-9) clip->setGainDB ((float) gainToDb (c.gain));
            if (! c.line.empty())
            {
                std::vector<gainline::Point> pts;
                for (auto& [x, a] : c.line) pts.push_back ({ c.offset + x * c.length, gainToDb (a) });
                gainline::setPoints (*clip, pts);
                ++report.gainLines;
            }
            if (c.fadeIn > 0)
            {
                fades::setLength (*clip, true, te::TimeDuration::fromSeconds (juce::jmin (c.length, c.fadeIn)));
                fades::setSpec (*clip, true, c.inSpec);
            }
            if (c.fadeOut > 0)
            {
                fades::setLength (*clip, false, te::TimeDuration::fromSeconds (juce::jmin (c.length, c.fadeOut)));
                fades::setSpec (*clip, false, c.outSpec);
            }
        }
    }
};

OmfImporter::OmfImporter (const juce::File& omfFile, const AafOptions& o) : impl (std::make_unique<Impl>())
{
    impl->file = omfFile;
    impl->options = o;
    impl->report.format = "OMF";
    impl->formats.registerBasicFormats();
    if (impl->options.mediaFolder == juce::File())
        impl->options.mediaFolder = omfFile.getSiblingFile (omfFile.getFileNameWithoutExtension() + " Media");
}

OmfImporter::~OmfImporter() = default;

const AafReport& OmfImporter::getReport() const { return impl->report; }

bool OmfImporter::prepare (std::function<bool (double)> progress)
{
    auto& r = impl->report;
    if (! impl->open()) return false;
    if (impl->reader->tracks.empty()) { r.error = "it has no audio"; return false; }
    if (progress && ! progress (0.15)) { r.error = "cancelled"; return false; }
    if (! impl->prepareMedia (progress)) { r.error = "cancelled"; return false; }
    if (progress && ! progress (0.85)) { r.error = "cancelled"; return false; }
    impl->resolveSources();
    impl->prepared = true;
    return true;
}

AafReport OmfImporter::apply (te::Edit& edit)
{
    auto& report = impl->report;
    if (! impl->prepared) { if (report.error.isEmpty()) report.error = "not read yet"; return report; }
    for (auto& t : impl->reader->tracks) impl->addTrack (edit, t);
    if (impl->options.takeTimecode && report.rateIndex >= 0)
    {
        tc::setRate (edit, report.rateIndex, &edit.getUndoManager());
        tc::setStart (edit, report.startSeconds - impl->options.at.inSeconds(), &edit.getUndoManager());
    }
    report.ok = true;
    return report;
}

AafReport importOmf (te::Edit& edit, const juce::File& omfFile, const AafOptions& options, std::function<bool (double)> progress)
{
    OmfImporter imp (omfFile, options);
    if (! imp.prepare (progress)) return imp.getReport();
    return imp.apply (edit);
}

AafReport inspectOmf (const juce::File& omfFile)
{
    AafReport r;
    r.format = "OMF";
    omf::File f;
    if (! f.open (omfFile)) { r.error = f.getError(); return r; }
    Reader reader (f, r);
    if (! reader.read()) return r;
    r.tracks = (int) reader.tracks.size();
    for (auto& t : reader.tracks) r.clips += (int) t.clips.size();
    r.ok = true;
    return r;
}
}
