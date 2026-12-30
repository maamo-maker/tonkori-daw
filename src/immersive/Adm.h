#pragma once
// Tonkori Immersive, phase 7 (Build 55, lane C): the Audio Definition Model (ITU-R BS.2076) in BW64 (BS.2088).
// Tonkori's own code, no library. A Document is what an ADM file holds that Tonkori plays: beds (DirectSpeakers
// packs, by the BS.2094 common definitions when the layout is one of them, else defined in the file) and objects
// (Objects channels, each a list of audioBlockFormats over time with the scene's metadata). Times are written as
// BS.2076-1's hh:mm:ss.zzzzz, which most tools read, when every time falls on 10 microseconds, else in BS.2076-2's
// sample form (hh:mm:ss.nnnnnS48000); either way they come back exact. Positions go to 17 significant digits.
// Between blocks an object moves as the ADM says: from the previous block's position to its own, over the whole
// block, or over its jumpPosition's interpolationLength (0: a step). HOA, Matrix and Binaural items are named and
// left out (ambisonics is phase 9).

#include <JuceHeader.h>
#include <map>
#include <optional>
#include <vector>
#include "Scene.h"
#include "Bw64.h"
#include "AdmCommon.h"

namespace tonkori::immersive::adm
{
    struct Block
    {
        double rtime = 0, duration = 0;        // seconds; duration 0: open (to the end)
        ObjectMeta meta;
        bool jump = false;                     // jumpPosition: move over interpolationLength (0: a step), not the whole block
        double interpolationLength = 0;
    };

    struct Object
    {
        juce::String name;
        int track = 0;                         // the file's track, from 0
        std::vector<Block> blocks;
    };

    struct Bed
    {
        juce::String name;
        Layout layout;
        std::vector<int> tracks;               // one per speaker, in the layout's order
    };

    struct Document
    {
        juce::String programme = "Tonkori Immersive";
        double sampleRate = 48000;
        std::vector<Bed> beds;
        std::vector<Object> objects;

        int numTracks() const
        {
            int n = 0;
            for (auto& b : beds) for (int t : b.tracks) n = std::max (n, t + 1);
            for (auto& o : objects) n = std::max (n, o.track + 1);
            return n;
        }
    };

    struct Report
    {
        bool ok = false;
        juce::String error;
        int beds = 0, objects = 0, blocks = 0, tracks = 0;
        juce::StringArray remarks;

        juce::String summary() const
        {
            juce::StringArray s;
            s.add (juce::String (beds) + (beds == 1 ? " bed, " : " beds, ") + juce::String (objects) + (objects == 1 ? " object" : " objects")
                   + " (" + juce::String (blocks) + " blocks), " + juce::String (tracks) + (tracks == 1 ? " track" : " tracks"));
            for (auto& r : remarks) s.add (r);
            return s.joinIntoString ("; ");
        }
    };

    //==============================================================================
    /** Where the object is at time t (seconds), by the ADM's interpolation between blocks. */
    inline Position positionAt (const Object& o, double t)
    {
        if (o.blocks.empty()) return {};
        size_t k = 0;
        for (size_t i = 0; i < o.blocks.size(); ++i) if (o.blocks[i].rtime <= t + 1e-12) k = i;
        const auto& b = o.blocks[k];
        if (k == 0) return b.meta.position;
        const auto& prev = o.blocks[k - 1].meta.position;
        const double len = b.jump ? b.interpolationLength : b.duration;
        if (len <= 0 || t >= b.rtime + len || prev.cartesian != b.meta.position.cartesian) return b.meta.position;
        const double f = std::max (0.0, (t - b.rtime) / len);
        auto lerp = [f] (double a, double c) { return a + (c - a) * f; };
        auto p = b.meta.position;
        if (p.cartesian) { p.x = lerp (prev.x, p.x); p.y = lerp (prev.y, p.y); p.z = lerp (prev.z, p.z); }
        else { p.azimuth = lerp (prev.azimuth, p.azimuth); p.elevation = lerp (prev.elevation, p.elevation); p.distance = lerp (prev.distance, p.distance); }
        return p;
    }

    namespace detail
    {
        inline juce::String num (double v)
        {
            if (v == std::round (v) && std::abs (v) < 1e15) return juce::String ((juce::int64) v);
            return juce::String::formatted ("%.17g", v);
        }

        inline juce::String hex (int n, int digits) { return juce::String::toHexString (n).paddedLeft ('0', digits).toUpperCase(); }

        inline bool onTenMicroseconds (double seconds) { return std::abs (seconds * 1e5 - std::round (seconds * 1e5)) < 1e-6; }

        /** An ADM time: BS.2076-1's hh:mm:ss.zzzzz when `decimal5` (every time in the file falls on 10 microseconds), else
            BS.2076-2's sample form when the time falls on a sample, else nine decimals. */
        inline juce::String timeString (double seconds, double rate, bool decimal5)
        {
            const auto r = (juce::int64) std::llround (rate);
            const double samples = seconds * (double) r;
            auto prefix = [] (juce::int64 whole) { return juce::String::formatted ("%02d:%02d:%02d", (int) (whole / 3600), (int) ((whole / 60) % 60), (int) (whole % 60)); };
            if (decimal5)
            {
                const auto units = (juce::int64) std::llround (seconds * 1e5);
                return prefix (units / 100000) + "." + juce::String::formatted ("%05d", (int) (units % 100000));
            }
            if (r > 0 && std::abs (samples - std::round (samples)) < 1e-6)
            {
                const auto s = (juce::int64) std::llround (samples);
                return prefix (s / r) + "." + juce::String (s % r) + "S" + juce::String (r);
            }
            const auto whole = (juce::int64) std::floor (seconds);
            return prefix (whole) + "." + juce::String::formatted ("%09lld", (long long) std::llround ((seconds - (double) whole) * 1e9));
        }

        inline double parseTime (const juce::String& t, bool& ok)
        {
            ok = false;
            auto parts = juce::StringArray::fromTokens (t.trim(), ":", "");
            if (parts.size() != 3) return 0;
            const double h = parts[0].getDoubleValue(), m = parts[1].getDoubleValue();
            const auto sec = parts[2];
            double s = 0;
            if (sec.containsChar ('S'))
            {
                const auto whole = sec.upToFirstOccurrenceOf (".", false, false).getLargeIntValue();
                const auto frac = sec.fromFirstOccurrenceOf (".", false, false);
                const auto n = frac.upToFirstOccurrenceOf ("S", false, false).getLargeIntValue();
                const auto d = frac.fromFirstOccurrenceOf ("S", false, false).getLargeIntValue();
                if (d <= 0) return 0;
                s = (double) whole + (double) n / (double) d;
            }
            else s = sec.getDoubleValue();
            ok = true;
            return (h * 60 + m) * 60 + s;
        }

        inline juce::String local (const juce::XmlElement& e) { return e.getTagName().fromLastOccurrenceOf (":", false, false); }

        inline const juce::XmlElement* child (const juce::XmlElement& e, const juce::String& name)
        {
            for (auto* c : e.getChildIterator()) if (! c->isTextElement() && local (*c) == name) return c;
            return nullptr;
        }

        inline std::vector<const juce::XmlElement*> children (const juce::XmlElement& e, const juce::String& name)
        {
            std::vector<const juce::XmlElement*> v;
            for (auto* c : e.getChildIterator()) if (! c->isTextElement() && local (*c) == name) v.push_back (c);
            return v;
        }

        inline const juce::XmlElement* find (const juce::XmlElement& e, const juce::String& name)
        {
            if (local (e) == name) return &e;
            for (auto* c : e.getChildIterator()) if (! c->isTextElement()) if (auto* f = find (*c, name)) return f;
            return nullptr;
        }

        inline juce::String text (const juce::XmlElement* e) { return e != nullptr ? e->getAllSubText().trim() : juce::String(); }
        inline double dval (const juce::XmlElement* e, double def) { return e != nullptr && text (e).isNotEmpty() ? text (e).getDoubleValue() : def; }
        inline bool flag (const juce::XmlElement* e) { const auto t = text (e).toLowerCase(); return t == "1" || t == "true"; }

        inline juce::XmlElement* add (juce::XmlElement& parent, const juce::String& tag, const juce::String& txt = {})
        {
            auto* e = parent.createNewChildElement (tag);
            if (txt.isNotEmpty()) e->addTextElement (txt);
            return e;
        }

        inline const common::Channel* commonChannel (const juce::String& id)
        {
            for (auto& c : common::channels()) if (id.equalsIgnoreCase (c.id)) return &c;
            return nullptr;
        }

        inline const common::Pack* commonPack (const juce::String& id)
        {
            for (auto& p : common::packs()) if (id.equalsIgnoreCase (p.id)) return &p;
            return nullptr;
        }

        inline juce::String bedLabel (const juce::String& label)
        {
            const auto l = label.fromLastOccurrenceOf (":", false, false).trim();
            if (l == "LFE" || l == "LFEL") return "LFE1";
            if (l == "LFER") return "LFE2";
            return l;
        }

        /** The common pack whose channels carry exactly this layout's labels, in its order. */
        inline const common::Pack* commonPackFor (const Layout& l)
        {
            for (auto& p : common::packs())
            {
                if ((int) p.channels.size() != l.channels()) continue;
                bool same = true;
                for (size_t i = 0; same && i < p.channels.size(); ++i)
                {
                    auto* c = commonChannel (p.channels[i]);
                    same = c != nullptr && bedLabel (c->label) == l.speakers[i].label;
                }
                if (same) return &p;
            }
            return nullptr;
        }

        /** A preset whose labels match, in order. */
        inline const Layout* presetFor (const std::vector<juce::String>& labels)
        {
            for (auto& l : presets())
            {
                if ((size_t) l.channels() != labels.size()) continue;
                bool same = true;
                for (size_t i = 0; same && i < labels.size(); ++i) same = l.speakers[i].label == labels[i];
                if (same) return &l;
            }
            return nullptr;
        }

        inline void writeBlock (juce::XmlElement& parent, const juce::String& id, const Block& b, double rate, bool decimal5)
        {
            auto* e = add (parent, "audioBlockFormat");
            e->setAttribute ("audioBlockFormatID", id);
            e->setAttribute ("rtime", timeString (b.rtime, rate, decimal5));
            if (b.duration > 0) e->setAttribute ("duration", timeString (b.duration, rate, decimal5));
            const auto& m = b.meta;
            const auto& p = m.position;
            if (p.cartesian)
            {
                add (*e, "cartesian", "1");
                add (*e, "position", num (p.x))->setAttribute ("coordinate", "X");
                add (*e, "position", num (p.y))->setAttribute ("coordinate", "Y");
                add (*e, "position", num (p.z))->setAttribute ("coordinate", "Z");
            }
            else
            {
                add (*e, "position", num (p.azimuth))->setAttribute ("coordinate", "azimuth");
                add (*e, "position", num (p.elevation))->setAttribute ("coordinate", "elevation");
                add (*e, "position", num (p.distance))->setAttribute ("coordinate", "distance");
            }
            if (m.width != 0) add (*e, "width", num (m.width));
            if (m.height != 0) add (*e, "height", num (m.height));
            if (m.depth != 0) add (*e, "depth", num (m.depth));
            if (m.gain != 1.0) add (*e, "gain", num (m.gain));
            if (m.channelLock) add (*e, "channelLock", "1")->setAttribute ("maxDistance", num (m.channelLockMaxDistance));
            if (m.divergence != 0) add (*e, "objectDivergence", num (m.divergence))->setAttribute (p.cartesian ? "positionRange" : "azimuthRange", num (m.divergenceRange));
            if (b.jump) add (*e, "jumpPosition", "1")->setAttribute ("interpolationLength", num (b.interpolationLength));
            if (! m.zones.empty())
            {
                auto* ze = add (*e, "zoneExclusion");
                for (auto& z : m.zones)
                {
                    auto* zz = add (*ze, "zone", "zone");
                    if (z.cartesian)
                    {
                        zz->setAttribute ("minX", num (z.minX)); zz->setAttribute ("maxX", num (z.maxX));
                        zz->setAttribute ("minY", num (z.minY)); zz->setAttribute ("maxY", num (z.maxY));
                        zz->setAttribute ("minZ", num (z.minZ)); zz->setAttribute ("maxZ", num (z.maxZ));
                    }
                    else
                    {
                        zz->setAttribute ("minElevation", num (z.minY)); zz->setAttribute ("maxElevation", num (z.maxY));
                        zz->setAttribute ("minAzimuth", num (z.minX)); zz->setAttribute ("maxAzimuth", num (z.maxX));
                    }
                }
            }
            if (m.screenRef) add (*e, "screenRef", "1");
        }

        inline Block readObjectBlock (const juce::XmlElement& e, bool& timed)
        {
            Block b;
            bool okR = false, okD = false;
            if (e.hasAttribute ("rtime")) b.rtime = parseTime (e.getStringAttribute ("rtime"), okR);
            if (e.hasAttribute ("duration")) b.duration = parseTime (e.getStringAttribute ("duration"), okD);
            timed = okR || okD;
            auto& m = b.meta;
            auto& p = m.position;
            bool hasXyz = false, hasPolar = false;
            for (auto* pe : children (e, "position"))
            {
                const auto c = pe->getStringAttribute ("coordinate");
                const double v = text (pe).getDoubleValue();
                if (c == "X") { p.x = v; hasXyz = true; } else if (c == "Y") { p.y = v; hasXyz = true; } else if (c == "Z") { p.z = v; hasXyz = true; }
                else if (c == "azimuth") { p.azimuth = v; hasPolar = true; } else if (c == "elevation") { p.elevation = v; hasPolar = true; }
                else if (c == "distance") { p.distance = v; hasPolar = true; }
            }
            p.cartesian = child (e, "cartesian") != nullptr ? flag (child (e, "cartesian")) : (hasXyz && ! hasPolar);
            if (p.cartesian && ! hasXyz) { p.x = 0; p.y = 0; p.z = 0; }
            if (auto* g = child (e, "gain"))
            {
                const double v = text (g).getDoubleValue();
                m.gain = g->getStringAttribute ("gainUnit") == "dB" ? juce::Decibels::decibelsToGain (v, -1000.0) : v;
            }
            m.width = dval (child (e, "width"), 0); m.height = dval (child (e, "height"), 0); m.depth = dval (child (e, "depth"), 0);
            if (auto* cl = child (e, "channelLock")) { m.channelLock = flag (cl); m.channelLockMaxDistance = cl->getDoubleAttribute ("maxDistance", 2.0); }
            if (auto* dv = child (e, "objectDivergence"))
            {
                m.divergence = text (dv).getDoubleValue();
                if (dv->hasAttribute ("azimuthRange")) m.divergenceRange = dv->getDoubleAttribute ("azimuthRange");
                else if (dv->hasAttribute ("positionRange")) m.divergenceRange = dv->getDoubleAttribute ("positionRange");
                else m.divergenceRange = p.cartesian ? 0.0 : 45.0;
            }
            if (auto* jp = child (e, "jumpPosition")) { b.jump = flag (jp); b.interpolationLength = b.jump ? jp->getDoubleAttribute ("interpolationLength", 0.0) : 0.0; }
            if (auto* ze = child (e, "zoneExclusion"))
                for (auto* z : children (*ze, "zone"))
                {
                    Zone zone;
                    zone.cartesian = z->hasAttribute ("minX");
                    if (zone.cartesian)
                    {
                        zone.minX = z->getDoubleAttribute ("minX"); zone.maxX = z->getDoubleAttribute ("maxX");
                        zone.minY = z->getDoubleAttribute ("minY"); zone.maxY = z->getDoubleAttribute ("maxY");
                        zone.minZ = z->getDoubleAttribute ("minZ"); zone.maxZ = z->getDoubleAttribute ("maxZ");
                    }
                    else
                    {
                        zone.minX = z->getDoubleAttribute ("minAzimuth"); zone.maxX = z->getDoubleAttribute ("maxAzimuth");
                        zone.minY = z->getDoubleAttribute ("minElevation"); zone.maxY = z->getDoubleAttribute ("maxElevation");
                    }
                    m.zones.push_back (zone);
                }
            m.screenRef = flag (child (e, "screenRef"));
            return b;
        }
    }

    //==============================================================================
    /** The document as ADM XML (BS.2076-2, in ebuCoreMain), and the chna entries for its tracks. */
    inline juce::String toAxml (const Document& d, std::vector<bw64::ChnaEntry>& chna)
    {
        using namespace detail;
        chna.clear();
        juce::XmlElement root ("ebuCoreMain");
        root.setAttribute ("xmlns", "urn:ebu:metadata-schema:ebuCore_2017");
        auto* afe = add (*add (*add (root, "coreMetadata"), "format"), "audioFormatExtended");
        // BS.2076-1, which most tools read, when every time fits its five decimals; else BS.2076-2's sample-exact times
        bool decimal5 = true;
        for (auto& o : d.objects) for (auto& b : o.blocks) decimal5 = decimal5 && onTenMicroseconds (b.rtime) && onTenMicroseconds (b.duration);
        afe->setAttribute ("version", decimal5 ? "ITU-R_BS.2076-1" : "ITU-R_BS.2076-2");

        auto* prog = add (*afe, "audioProgramme");
        prog->setAttribute ("audioProgrammeID", "APR_1001");
        prog->setAttribute ("audioProgrammeName", d.programme);
        add (*prog, "audioContentIDRef", "ACO_1001");
        auto* content = add (*afe, "audioContent");
        content->setAttribute ("audioContentID", "ACO_1001");
        content->setAttribute ("audioContentName", d.programme);

        const int numTracks = d.numTracks();
        auto uid = [] (int track) { return "ATU_" + hex (track + 1, 8); };
        struct Own { juce::String pack, channel, trackFormat, stream, name, type; };
        std::vector<juce::XmlElement*> objectEls;
        std::vector<std::pair<int, std::pair<juce::String, juce::String>>> trackRefs;     // track -> (track format, pack)
        int nextObject = 0x1001, nextOwnBed = 0x1001, nextOwnObject = 0x1001;
        std::vector<Own> owns;
        std::vector<std::pair<juce::String, std::vector<Block>>> ownBlocks;
        std::vector<std::pair<juce::String, const Speaker*>> ownSpeakers;

        for (auto& bed : d.beds)
        {
            auto* ao = add (*afe, "audioObject");
            const auto aoId = "AO_" + hex (nextObject++, 4);
            ao->setAttribute ("audioObjectID", aoId);
            ao->setAttribute ("audioObjectName", bed.name.isNotEmpty() ? bed.name : bed.layout.name);
            add (*content, "audioObjectIDRef", aoId);
            juce::String packId;
            std::vector<juce::String> trackFormats;
            if (auto* cp = commonPackFor (bed.layout))
            {
                packId = cp->id;
                for (auto* c : cp->channels) trackFormats.push_back (juce::String ("AT_") + juce::String (c).substring (3) + "_01");
            }
            else
            {
                packId = "AP_0001" + hex (nextOwnBed, 4);
                Own pack { packId, {}, {}, {}, bed.name.isNotEmpty() ? bed.name : bed.layout.name, "DirectSpeakers" };
                owns.push_back (pack);
                for (auto& sp : bed.layout.speakers)
                {
                    const auto n = hex (nextOwnBed++, 4);
                    Own ch { packId, "AC_0001" + n, "AT_0001" + n + "_01", "AS_0001" + n, sp.label, "DirectSpeakers" };
                    owns.push_back (ch);
                    ownSpeakers.push_back ({ ch.channel, &sp });
                    trackFormats.push_back (ch.trackFormat);
                }
            }
            add (*ao, "audioPackFormatIDRef", packId);
            for (size_t i = 0; i < bed.tracks.size(); ++i)
            {
                add (*ao, "audioTrackUIDRef", uid (bed.tracks[i]));
                trackRefs.push_back ({ bed.tracks[i], { i < trackFormats.size() ? trackFormats[i] : juce::String(), packId } });
            }
            objectEls.push_back (ao);
        }
        for (auto& o : d.objects)
        {
            auto* ao = add (*afe, "audioObject");
            const auto aoId = "AO_" + hex (nextObject++, 4);
            ao->setAttribute ("audioObjectID", aoId);
            ao->setAttribute ("audioObjectName", o.name);
            add (*content, "audioObjectIDRef", aoId);
            const auto n = hex (nextOwnObject++, 4);
            Own own { "AP_0003" + n, "AC_0003" + n, "AT_0003" + n + "_01", "AS_0003" + n, o.name, "Objects" };
            owns.push_back (own);
            ownBlocks.push_back ({ own.channel, o.blocks });
            add (*ao, "audioPackFormatIDRef", own.pack);
            add (*ao, "audioTrackUIDRef", uid (o.track));
            trackRefs.push_back ({ o.track, { own.trackFormat, own.pack } });
        }

        // packs, channels, stream and track formats defined in this file
        std::map<juce::String, std::vector<juce::String>> packChannels;
        std::map<juce::String, Own> packInfo;
        for (auto& w : owns)
        {
            if (w.channel.isEmpty()) { packInfo[w.pack] = w; continue; }
            packChannels[w.pack].push_back (w.channel);
            if (packInfo.count (w.pack) == 0) packInfo[w.pack] = w;
        }
        for (auto& [pack, chans] : packChannels)
        {
            auto& info = packInfo[pack];
            auto* pf = add (*afe, "audioPackFormat");
            pf->setAttribute ("audioPackFormatID", pack);
            pf->setAttribute ("audioPackFormatName", info.name);
            pf->setAttribute ("typeLabel", info.type == "Objects" ? "0003" : "0001");
            pf->setAttribute ("typeDefinition", info.type);
            for (auto& c : chans) add (*pf, "audioChannelFormatIDRef", c);
        }
        for (auto& w : owns)
        {
            if (w.channel.isEmpty()) continue;
            auto* cf = add (*afe, "audioChannelFormat");
            cf->setAttribute ("audioChannelFormatID", w.channel);
            cf->setAttribute ("audioChannelFormatName", w.name);
            cf->setAttribute ("typeLabel", w.type == "Objects" ? "0003" : "0001");
            cf->setAttribute ("typeDefinition", w.type);
            if (w.type == "Objects")
            {
                for (auto& [ch, blocks] : ownBlocks)
                    if (ch == w.channel)
                        for (size_t k = 0; k < blocks.size(); ++k)
                            writeBlock (*cf, "AB_" + w.channel.substring (3) + "_" + hex ((int) k + 1, 8), blocks[k], d.sampleRate, decimal5);
            }
            else
                for (auto& [ch, sp] : ownSpeakers)
                    if (ch == w.channel)
                    {
                        auto* b = add (*cf, "audioBlockFormat");
                        b->setAttribute ("audioBlockFormatID", "AB_" + w.channel.substring (3) + "_00000001");
                        add (*b, "speakerLabel", sp->label);
                        add (*b, "position", num (sp->azimuth))->setAttribute ("coordinate", "azimuth");
                        add (*b, "position", num (sp->elevation))->setAttribute ("coordinate", "elevation");
                        add (*b, "position", num (sp->distance))->setAttribute ("coordinate", "distance");
                        if (sp->lfe) { auto* fr = add (*cf, "frequency", "120"); fr->setAttribute ("typeDefinition", "lowPass"); }
                    }
        }
        for (auto& w : owns)
        {
            if (w.channel.isEmpty()) continue;
            auto* sf = add (*afe, "audioStreamFormat");
            sf->setAttribute ("audioStreamFormatID", w.stream);
            sf->setAttribute ("audioStreamFormatName", w.name);
            sf->setAttribute ("formatLabel", "0001");
            sf->setAttribute ("formatDefinition", "PCM");
            add (*sf, "audioChannelFormatIDRef", w.channel);
            add (*sf, "audioTrackFormatIDRef", w.trackFormat);
            auto* tf = add (*afe, "audioTrackFormat");
            tf->setAttribute ("audioTrackFormatID", w.trackFormat);
            tf->setAttribute ("audioTrackFormatName", w.name);
            tf->setAttribute ("formatLabel", "0001");
            tf->setAttribute ("formatDefinition", "PCM");
            add (*tf, "audioStreamFormatIDRef", w.stream);
        }
        std::sort (trackRefs.begin(), trackRefs.end(), [] (auto& a, auto& b) { return a.first < b.first; });
        for (auto& [track, refs] : trackRefs)
        {
            auto* tu = add (*afe, "audioTrackUID");
            tu->setAttribute ("UID", uid (track));
            tu->setAttribute ("sampleRate", (int) std::llround (d.sampleRate));
            tu->setAttribute ("bitDepth", 24);
            add (*tu, "audioTrackFormatIDRef", refs.first);
            add (*tu, "audioPackFormatIDRef", refs.second);
            chna.push_back ({ track + 1, uid (track), refs.first, refs.second });
        }
        juce::ignoreUnused (numTracks);
        juce::XmlElement::TextFormat fmt;
        return root.toString (fmt);
    }

    //==============================================================================
    /** ADM XML and its chna entries into a document. */
    inline bool fromAxml (const juce::String& axml, const std::vector<bw64::ChnaEntry>& chna, double rate, Document& d, Report& report)
    {
        using namespace detail;
        d = {};
        d.sampleRate = rate;
        std::unique_ptr<juce::XmlElement> xml (juce::parseXML (axml));
        if (xml == nullptr) { report.error = "the ADM XML (axml) cannot be read"; return false; }
        auto* afe = find (*xml, "audioFormatExtended");
        if (afe == nullptr) { report.error = "the axml chunk holds no ADM (no audioFormatExtended)"; return false; }

        std::map<juce::String, const juce::XmlElement*> packs, channels, trackFormats, streams, uids;
        for (auto* c : afe->getChildIterator())
        {
            if (c->isTextElement()) continue;
            const auto n = local (*c);
            if (n == "audioPackFormat") packs[c->getStringAttribute ("audioPackFormatID").toUpperCase()] = c;
            else if (n == "audioChannelFormat") channels[c->getStringAttribute ("audioChannelFormatID").toUpperCase()] = c;
            else if (n == "audioTrackFormat") trackFormats[c->getStringAttribute ("audioTrackFormatID").toUpperCase()] = c;
            else if (n == "audioStreamFormat") streams[c->getStringAttribute ("audioStreamFormatID").toUpperCase()] = c;
            else if (n == "audioTrackUID") uids[c->getStringAttribute ("UID").toUpperCase()] = c;
            else if (n == "audioProgramme" && d.programme == Document().programme) d.programme = c->getStringAttribute ("audioProgrammeName", d.programme);
        }

        std::map<juce::String, int> trackOf;               // track UID -> the file's track, from 0
        std::map<juce::String, juce::String> trackRefOf;
        for (auto& e : chna) { trackOf[e.uid.toUpperCase()] = e.track - 1; trackRefOf[e.uid.toUpperCase()] = e.trackRef.toUpperCase(); }

        // the channel format a track UID carries
        auto channelOfUid = [&] (const juce::String& uidId) -> juce::String
        {
            juce::String trackRef = trackRefOf.count (uidId) ? trackRefOf[uidId] : juce::String();
            if (auto it = uids.find (uidId); it != uids.end())
            {
                if (auto* cr = child (*it->second, "audioChannelFormatIDRef")) return text (cr).toUpperCase();
                if (trackRef.isEmpty()) if (auto* tr = child (*it->second, "audioTrackFormatIDRef")) trackRef = text (tr).toUpperCase();
            }
            if (trackRef.isEmpty()) return {};
            if (auto it = trackFormats.find (trackRef); it != trackFormats.end())
                if (auto* sr = child (*it->second, "audioStreamFormatIDRef"))
                    if (auto st = streams.find (text (sr).toUpperCase()); st != streams.end())
                        if (auto* cr = child (*st->second, "audioChannelFormatIDRef")) return text (cr).toUpperCase();
            // the common definitions, and files that skip the stream: AT_yyyyxxxx_nn carries AC_yyyyxxxx
            return "AC_" + trackRef.substring (3, 11);
        };

        std::function<void (const juce::String&, std::vector<juce::String>&, juce::String&)> packChannelList;
        packChannelList = [&] (const juce::String& packId, std::vector<juce::String>& out, juce::String& type)
        {
            if (auto it = packs.find (packId); it != packs.end())
            {
                if (type.isEmpty()) type = it->second->getStringAttribute ("typeDefinition");
                if (type.isEmpty())
                {
                    const auto label = it->second->getStringAttribute ("typeLabel");
                    type = label == "0001" ? "DirectSpeakers" : label == "0002" ? "Matrix" : label == "0003" ? "Objects" : label == "0004" ? "HOA" : label == "0005" ? "Binaural" : "";
                }
                for (auto* cr : children (*it->second, "audioChannelFormatIDRef")) out.push_back (text (cr).toUpperCase());
                for (auto* pr : children (*it->second, "audioPackFormatIDRef")) packChannelList (text (pr).toUpperCase(), out, type);
            }
            else if (auto* cp = commonPack (packId))
            {
                if (type.isEmpty()) type = "DirectSpeakers";
                for (auto* c : cp->channels) out.push_back (juce::String (c).toUpperCase());
            }
        };

        int skipped = 0;
        juce::StringArray skippedTypes;
        for (auto* ao : children (*afe, "audioObject"))
        {
            const auto name = ao->getStringAttribute ("audioObjectName");
            std::vector<juce::String> uidList;
            for (auto* r : children (*ao, "audioTrackUIDRef")) uidList.push_back (text (r).toUpperCase());
            for (auto* pr : children (*ao, "audioPackFormatIDRef"))
            {
                std::vector<juce::String> chans;
                juce::String type;
                packChannelList (text (pr).toUpperCase(), chans, type);
                // which track each of the pack's channels is on
                std::map<juce::String, int> trackOfChannel;
                for (auto& u : uidList)
                    if (trackOf.count (u)) trackOfChannel[channelOfUid (u)] = trackOf[u];
                if (type == "Objects")
                {
                    for (auto& ch : chans)
                    {
                        auto it = channels.find (ch);
                        if (it == channels.end() || trackOfChannel.count (ch) == 0) { report.remarks.add (name + ": an object channel without audio or definition was left out"); continue; }
                        Object o;
                        o.name = chans.size() > 1 ? name + " " + it->second->getStringAttribute ("audioChannelFormatName") : name;
                        o.track = trackOfChannel[ch];
                        for (auto* be : children (*it->second, "audioBlockFormat"))
                        {
                            bool timed = false;
                            o.blocks.push_back (readObjectBlock (*be, timed));
                        }
                        std::stable_sort (o.blocks.begin(), o.blocks.end(), [] (const Block& a, const Block& b) { return a.rtime < b.rtime; });
                        report.blocks += (int) o.blocks.size();
                        d.objects.push_back (o);
                    }
                }
                else if (type == "DirectSpeakers")
                {
                    Bed bed;
                    bed.name = name;
                    std::vector<juce::String> labels;
                    bool all = ! chans.empty();
                    for (auto& ch : chans)
                    {
                        Speaker sp;
                        if (auto it = channels.find (ch); it != channels.end())
                        {
                            const auto* blk = child (*it->second, "audioBlockFormat");
                            if (blk != nullptr)
                            {
                                sp.label = bedLabel (text (child (*blk, "speakerLabel")));
                                std::map<juce::String, std::pair<std::optional<double>, std::optional<double>>> bounds;   // coordinate: min, max
                                for (auto* pe : children (*blk, "position"))
                                {
                                    const auto c = pe->getStringAttribute ("coordinate");
                                    const double v = text (pe).getDoubleValue();
                                    if (pe->hasAttribute ("bound"))                  // a bounded position's min or max (BS.2076)
                                    {
                                        const auto which = pe->getStringAttribute ("bound");
                                        if (which == "min") bounds[c].first = v; else if (which == "max") bounds[c].second = v;
                                        continue;
                                    }
                                    if (c == "azimuth") sp.azimuth = v;
                                    else if (c == "elevation") sp.elevation = v;
                                    else if (c == "distance") sp.distance = v;
                                }
                                if (! bounds.empty())
                                {
                                    auto range = [&] (const char* c, double value, double& lo, double& hi)
                                    {
                                        auto it = bounds.find (c);
                                        lo = it != bounds.end() && it->second.first.has_value() ? *it->second.first : value;
                                        hi = it != bounds.end() && it->second.second.has_value() ? *it->second.second : value;
                                    };
                                    sp.bounded = true;
                                    range ("azimuth", sp.azimuth, sp.azimuthMin, sp.azimuthMax);
                                    range ("elevation", sp.elevation, sp.elevationMin, sp.elevationMax);
                                    range ("distance", sp.distance, sp.distanceMin, sp.distanceMax);
                                }
                            }
                            if (sp.label.isEmpty()) sp.label = it->second->getStringAttribute ("audioChannelFormatName");
                            if (auto* fr = child (*it->second, "frequency"); fr != nullptr && fr->getStringAttribute ("typeDefinition") == "lowPass") sp.lfe = true;
                        }
                        else if (auto* cc = commonChannel (ch))
                        {
                            sp.label = bedLabel (cc->label);
                            sp.azimuth = cc->azimuth; sp.elevation = cc->elevation; sp.distance = cc->distance; sp.lfe = cc->lfe;
                        }
                        else { all = false; continue; }
                        if (trackOfChannel.count (ch) == 0) { all = false; continue; }
                        labels.push_back (sp.label);
                        bed.layout.speakers.push_back (sp);
                        bed.tracks.push_back (trackOfChannel[ch]);
                    }
                    if (bed.tracks.empty()) continue;
                    if (! all) report.remarks.add (name + ": a speaker channel without audio was left out");
                    if (auto* pre = presetFor (labels)) bed.layout = *pre;
                    else { bed.layout.id = "custom"; bed.layout.name = name; }
                    if (bed.name.isEmpty()) bed.name = bed.layout.name;
                    d.beds.push_back (bed);
                }
                else
                {
                    ++skipped;
                    skippedTypes.addIfNotAlreadyThere (type.isNotEmpty() ? type : juce::String ("unknown"));
                }
            }
        }
        if (skipped > 0) report.remarks.add (juce::String (skipped) + " " + skippedTypes.joinIntoString ("/") + (skipped == 1 ? " item" : " items")
                                             + " left out (Tonkori Immersive reads beds and objects; ambisonics is phase 9)");
        if (d.beds.empty() && d.objects.empty() && skipped == 0) { report.error = "the ADM names no beds or objects with audio"; return false; }
        report.beds = (int) d.beds.size();
        report.objects = (int) d.objects.size();
        report.tracks = d.numTracks();
        report.ok = true;
        return true;
    }

    //==============================================================================
    /** The document and its tracks' audio (one channel per track) as an ADM BW64 file. */
    inline bool writeFile (const Document& d, const AudioPull& audio, int bits, const juce::File& f, Report& report, const std::function<bool (double)>& progress = {})
    {
        report = {};
        if (audio.channels < d.numTracks()) { report.error = "the audio has fewer tracks than the ADM names"; return false; }
        std::vector<bw64::ChnaEntry> chna;
        const auto axml = toAxml (d, chna);
        juce::String err;
        if (! bw64::write (f, audio, d.sampleRate, bits, false, axml, chna, err, progress)) { report.error = err; return false; }
        report.beds = (int) d.beds.size();
        report.objects = (int) d.objects.size();
        for (auto& o : d.objects) report.blocks += (int) o.blocks.size();
        report.tracks = audio.channels;
        report.ok = true;
        return true;
    }

    inline bool writeFile (const Document& d, const juce::AudioBuffer<float>& audio, int bits, const juce::File& f, Report& report)
    {
        return writeFile (d, AudioPull::of (audio, d.sampleRate), bits, f, report);
    }

    /** Reads the document, and opens its audio to be read a stretch at a time (when `audio` is given). */
    inline bool openFile (const juce::File& f, Document& d, AudioPull* audio, Report& report)
    {
        report = {};
        bw64::Info info;
        juce::String err;
        if (! bw64::open (f, info, audio, err)) { report.error = err; return false; }
        if (! info.hasAxml) { report.error = "this WAV file has no ADM (no axml chunk)"; return false; }
        if (! info.hasChna) { report.error = "the file has ADM but no chna chunk, which BS.2088 requires"; return false; }
        if (! fromAxml (info.axml, info.chna, info.rate, d, report)) return false;
        if (d.numTracks() > info.channels) { report.error = "the ADM names track " + juce::String (d.numTracks()) + " of a " + juce::String (info.channels) + "-channel file"; return false; }
        return true;
    }

    /** The same with the audio in memory. */
    inline bool readFile (const juce::File& f, Document& d, juce::AudioBuffer<float>* audio, Report& report)
    {
        AudioPull pull;
        if (! openFile (f, d, audio != nullptr ? &pull : nullptr, report)) return false;
        if (audio == nullptr) return true;
        if (pull.length > std::numeric_limits<int>::max()) { report.error = "the file is too long to read at once"; return false; }
        audio->setSize (pull.channels, (int) pull.length);
        if (! pull.read (0, (int) pull.length, *audio)) { report.error = "the audio is cut short"; return false; }
        return true;
    }
}
