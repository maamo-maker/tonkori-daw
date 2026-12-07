// Included by EngineSelfTest.cpp. OMF: the Bento container (round trip, TOC blocks read the way
// REAPER's and Ardour's loader reads them), the OMF Toolkit's own sample when present, and OMF
// export and import.

namespace omftest
{
    using namespace tonkori;

    /** The TOC read block by block, as the loader in REAPER and Ardour reads it: each 1 KB block
        on its own, stopping at an end-of-buffer marker. Returns the number of entries, or -1 if
        an entry crosses a block. */
    inline int blockwiseEntries (const juce::File& f)
    {
        juce::MemoryBlock b;
        f.loadFileAsData (b);
        const auto* d = static_cast<const uint8_t*> (b.getData());
        const auto n = b.getSize();
        if (n < 24) return -1;
        auto u32 = [d] (size_t at) { return (juce::uint32) d[at] | ((juce::uint32) d[at + 1] << 8) | ((juce::uint32) d[at + 2] << 16) | ((juce::uint32) d[at + 3] << 24); };
        const auto tocStart = u32 (n - 8), tocSize = u32 (n - 4);
        int entries = 0;
        for (size_t block = tocStart; block < (size_t) tocStart + tocSize; block += 1024)
        {
            size_t p = block;
            const size_t end = juce::jmin (block + 1024, (size_t) tocStart + tocSize);
            while (p < end)
            {
                const int c = d[p];
                int words = -1;
                if (c == 1) words = 3; else if (c == 2) words = 2; else if (c == 3 || c == 4 || c == 15) words = 1;
                else if (c == 5 || c == 6) words = 2; else if (c >= 10 && c <= 14) words = 1;
                if (words < 0) break;                       // end of buffer (24) or padding: next block
                if (p + 1 + 4 * (size_t) words > end) return -1;
                p += 1 + 4 * (size_t) words;
                ++entries;
            }
        }
        return entries;
    }

    /** The same TOC read straight through (end-of-buffer markers skipped): its number of entries. */
    inline int sequentialEntries (const juce::File& f)
    {
        juce::MemoryBlock b;
        f.loadFileAsData (b);
        const auto* d = static_cast<const uint8_t*> (b.getData());
        const auto n = b.getSize();
        auto u32 = [d] (size_t at) { return (juce::uint32) d[at] | ((juce::uint32) d[at + 1] << 8) | ((juce::uint32) d[at + 2] << 16) | ((juce::uint32) d[at + 3] << 24); };
        const size_t tocStart = u32 (n - 8), tocEnd = tocStart + u32 (n - 4);
        int entries = 0;
        for (size_t p = tocStart; p < tocEnd; )
        {
            const int c = d[p];
            if (c == 24) { p = tocStart + ((p - tocStart + 1 + 1023) / 1024) * 1024; continue; }
            if (c == 0xFF) { ++p; continue; }
            int words = c == 1 ? 3 : (c == 2 || c == 5 || c == 6) ? 2 : (c == 3 || c == 4 || c == 15 || (c >= 10 && c <= 14)) ? 1 : -1;
            if (words < 0) return -1;
            p += 1 + 4 * (size_t) words;
            ++entries;
        }
        return entries;
    }

    inline void bentoTests (const juce::File& dir)
    {
        const auto f = dir.getChildFile ("bento.omf");
        {
            bento::Writer w (f);
            omf::Builder b (w);
            b.setClass (omf::Builder::head, "HEAD");
            b.setInt16 (omf::Builder::head, "OMFI:HEAD:ByteOrder", 0x4949);
            std::vector<bento::u32> objs;
            for (int i = 0; i < 400; ++i)                    // enough for many TOC blocks
            {
                const auto o = b.create ("FILL");
                b.setLength (o, "OMFI:CPNT:Length", i * 1000);
                b.setString (o, "OMFI:MOBJ:Name", "Object " + juce::String (i));
                if (! objs.empty()) b.setRef (o, "OMFI:SLCT:Selected", objs.back());
                objs.push_back (o);
            }
            b.setRefs (omf::Builder::head, "OMFI:HEAD:Mobs", objs);
            juce::MemoryBlock big (100000);
            for (size_t i = 0; i < big.getSize(); ++i) big[i] = (char) (i * 7);
            juce::MemoryInputStream mis (big, false);
            const auto md = b.create ("WAVE");
            w.addStream (md, w.propertyName ("OMFI:WAVE:AudioData"), w.typeName ("omfi:DataValue"), mis, (juce::int64) big.getSize());
            check (w.finish(), "Bento: writes" + (w.isOk() ? juce::String() : ": " + w.getError()));
        }

        const int blockwise = blockwiseEntries (f), sequential = sequentialEntries (f);
        check (blockwise > 2000 && blockwise == sequential,
               "Bento: no TOC entry crosses a 1 KB block (" + juce::String (blockwise) + " entries block by block, " + juce::String (sequential) + " straight through)");

        omf::File r;
        const bool opened = r.open (f);
        check (opened, "Bento: reads back" + (opened ? juce::String() : ": " + r.getError()));
        if (! opened) return;
        const auto mobs = r.refs (r.header(), "OMFI:HEAD:Mobs");
        bool same = mobs.size() == 400;
        for (size_t i = 0; same && i < mobs.size(); ++i)
        {
            same = r.classOf (mobs[i]) == "FILL" && r.integer (mobs[i], "OMFI:CPNT:Length") == (juce::int64) i * 1000
                   && r.string (mobs[i], "OMFI:MOBJ:Name") == "Object " + juce::String ((int) i)
                   && (i == 0 || r.ref (mobs[i], "OMFI:SLCT:Selected") == mobs[i - 1]);
        }
        check (same, "Bento: 400 objects, their integers, strings and references read back");

        // the media value, streamed in and out
        bool media = false;
        for (auto& [id, o] : r.container().getObjects())
            if (r.classOf (id) == "WAVE")
            {
                juce::MemoryOutputStream mos;
                auto* v = r.value (id, "OMFI:WAVE:AudioData");
                media = v != nullptr && r.container().copy (*v, mos) && mos.getDataSize() == 100000
                        && static_cast<const uint8_t*> (mos.getData())[99999] == (uint8_t) (99999 * 7);
            }
        check (media, "Bento: a 100 KB value streams back intact");

        // label: little-endian, Bento 2.0, TOC and container sizes consistent
        juce::MemoryBlock all;
        f.loadFileAsData (all);
        const auto* d = static_cast<const uint8_t*> (all.getData());
        const auto n = all.getSize();
        const auto tocStart = (juce::uint32) d[n - 8] | ((juce::uint32) d[n - 7] << 8) | ((juce::uint32) d[n - 6] << 16) | ((juce::uint32) d[n - 5] << 24);
        const auto tocSize = (juce::uint32) d[n - 4] | ((juce::uint32) d[n - 3] << 8) | ((juce::uint32) d[n - 2] << 16) | ((juce::uint32) d[n - 1] << 24);
        check (tocStart + tocSize + 24 == n && tocStart % 4 == 0 && tocSize % 4 == 0 && d[n - 12] == 2 && d[n - 11] == 0,
               "Bento: label (version 2, little-endian) and TOC bounds");

        // damaged files are refused, never crash
        int refused = 0, total = 0;
        juce::Random rng (42);
        for (int k = 0; k < 300; ++k)
        {
            juce::MemoryBlock bad (all);
            auto* p = static_cast<uint8_t*> (bad.getData());
            const int hits = 1 + rng.nextInt (8);
            for (int h = 0; h < hits; ++h)
            {
                const auto at = (size_t) (k % 3 == 0 ? (int) tocStart + rng.nextInt ((int) tocSize) : rng.nextInt ((int) n));
                p[at] = (uint8_t) rng.nextInt (256);
            }
            if (k % 10 == 0) bad.setSize ((size_t) rng.nextInt ((int) n));
            const auto g = dir.getChildFile ("damaged.omf");
            g.replaceWithData (bad.getData(), bad.getSize());
            omf::File rd;
            ++total;
            if (! rd.open (g)) { ++refused; continue; }
            for (auto& [id, o] : rd.container().getObjects())          // and reading what's there is safe
            {
                rd.classOf (id);
                rd.refs (id, "OMFI:HEAD:Mobs");
                rd.string (id, "OMFI:MOBJ:Name");
            }
        }
        check (total == 300, "Bento: 300 damaged files read or refused without crashing (" + juce::String (refused) + " refused)");

        // The OMF Toolkit 2.1's own sample (from the AAF SDK's OMF converter tests), when present
        const auto sample = juce::File (juce::SystemStats::getEnvironmentVariable ("TK_OMF_SAMPLE", ""));
        if (sample.existsAsFile())
        {
            omf::File s;
            const bool ok = s.open (sample);
            check (ok, "OMF Toolkit sample opens" + (ok ? juce::String() : ": " + s.getError()));
            if (! ok) return;
            const auto all2 = s.refs (s.header(), "OMFI:HEAD:Mobs");
            juce::String cmob;
            int slots = 0;
            for (auto m : all2) if (s.classOf (m) == "CMOB") { cmob = s.string (m, "OMFI:MOBJ:Name"); slots = (int) s.refs (m, "OMFI:MOBJ:Slots").size(); }
            const auto md = s.refs (s.header(), "OMFI:HEAD:MediaData");
            bento::u64 aifc = 0;
            for (auto m : md) if (s.classOf (m) == "AIFC") if (auto* v = s.value (m, "OMFI:AIFC:AudioData")) aifc = v->size();
            check (all2.size() == 6 && cmob == "Lisa Mob" && slots == 5 && md.size() == 3 && aifc == 58932,
                   "OMF Toolkit sample: 6 mobs, composition \"" + cmob + "\" with " + juce::String (slots) + " slots, 3 media data, AIFC " + juce::String ((juce::int64) aifc) + " bytes");
            check (blockwiseEntries (sample) == sequentialEntries (sample) && blockwiseEntries (sample) > 0,
                   "OMF Toolkit sample: TOC read block by block matches (" + juce::String (blockwiseEntries (sample)) + " entries)");
        }
    }

    //==============================================================================
    /** The structure REAPER's and Ardour's OMF loader expects (its queries, as rules): every value it
        reads by offset sits past offset 0; each audio track's slot holds a sequence of source clips,
        fillers, transitions and nested scopes; a nested scope starts with its source clip and ends
        with a gain effect whose level is a constant or varying value; a source clip leads through a
        master mob to a file source mob named as a WAV file, whose data (embedded) is a whole RIFF
        file; transitions are mono audio dissolves. Returns what breaks a rule. */
    inline juce::StringArray loaderRules (const juce::File& file, bool embedded)
    {
        juce::StringArray bad;
        juce::MemoryBlock all;
        file.loadFileAsData (all);
        const auto* d = static_cast<const uint8_t*> (all.getData());
        const auto n = all.getSize();
        auto u32 = [d] (size_t at) { return (juce::uint32) d[at] | ((juce::uint32) d[at + 1] << 8) | ((juce::uint32) d[at + 2] << 16) | ((juce::uint32) d[at + 3] << 24); };
        const size_t tocStart = u32 (n - 8), tocEnd = tocStart + u32 (n - 4);
        juce::uint32 obj = 0, prop = 0;
        for (size_t p = tocStart; p < tocEnd; )
        {
            const int c = d[p];
            if (c == 24) { p = tocStart + ((p - tocStart + 1 + 1023) / 1024) * 1024; continue; }
            if (c == 0xFF) { ++p; continue; }
            if (c == 1) { obj = u32 (p + 1); prop = u32 (p + 5); }
            if (c == 2) prop = u32 (p + 1);
            // (the container property of the TOC object spans the whole file, from 0)
            if (c == 5 && u32 (p + 1) == 0 && u32 (p + 5) > 0 && ! (obj == 1 && prop == 5)) { bad.add ("a value at offset 0"); break; }
            const int words = c == 1 ? 3 : (c == 2 || c == 5 || c == 6) ? 2 : 1;
            p += 1 + 4 * (size_t) words;
        }

        omf::File f;
        if (! f.open (file)) { bad.add (f.getError()); return bad; }
        std::map<omf::Uid, bento::u32> mobs, data;
        for (auto m : f.refs (f.header(), "OMFI:HEAD:Mobs")) mobs[f.uid (m, "OMFI:MOBJ:MobID")] = m;
        for (auto m : f.refs (f.header(), "OMFI:HEAD:MediaData")) data[f.uid (m, "OMFI:MDAT:MobID")] = m;
        const auto primary = f.refs (f.header(), "OMFI:HEAD:PrimaryMobs");
        if (primary.size() != 1 || f.classOf (primary[0]) != "CMOB") { bad.add ("no primary composition"); return bad; }

        auto checkClip = [&] (bento::u32 sclp)
        {
            const auto mm = mobs.find (f.uid (sclp, "OMFI:SCLP:SourceID"));
            if (mm == mobs.end() || f.classOf (mm->second) != "MMOB") { bad.addIfNotAlreadyThere ("a clip not leading to a master mob"); return; }
            const auto slots = f.refs (mm->second, "OMFI:MOBJ:Slots");
            const auto seg = slots.empty() ? 0 : f.ref (slots[0], "OMFI:MSLT:Segment");
            const auto sm = mobs.find (f.uid (seg, "OMFI:SCLP:SourceID"));
            if (f.classOf (seg) != "SCLP" || sm == mobs.end() || f.classOf (sm->second) != "SMOB") { bad.addIfNotAlreadyThere ("a master mob not leading to a file"); return; }
            if (! f.string (sm->second, "OMFI:MOBJ:Name").endsWithIgnoreCase (".wav")) bad.addIfNotAlreadyThere ("a file source mob not named as a WAV");
            if (embedded)
            {
                const auto md = data.find (f.uid (sm->second, "OMFI:MOBJ:MobID"));
                const auto* v = md != data.end() ? f.value (md->second, "OMFI:WAVE:AudioData") : nullptr;
                if (v == nullptr || v->segments.size() != 1) { bad.addIfNotAlreadyThere ("media data missing or in pieces"); return; }
                bento::Value head = *v;
                head.segments[0].length = 4;
                const auto b = f.container().read (head, 4);
                if (b.getSize() != 4 || std::memcmp (b.getData(), "RIFF", 4) != 0) bad.addIfNotAlreadyThere ("media data isn't a RIFF file");
            }
        };

        int audio = 0;
        for (auto slot : f.refs (primary[0], "OMFI:MOBJ:Slots"))
        {
            const auto seg = f.ref (slot, "OMFI:MSLT:Segment");
            const auto desc = f.ref (slot, "OMFI:MSLT:TrackDesc");
            if (f.rational (slot, "OMFI:MSLT:EditRate").value (0) <= 0) bad.addIfNotAlreadyThere ("a slot without an edit rate");
            if (f.dataKind (seg) != "omfi:data:Sound") continue;
            ++audio;
            if (f.string (desc, "OMFI:TRKD:TrackName").isEmpty()) bad.addIfNotAlreadyThere ("an audio track without a name");
            if (f.classOf (seg) != "SEQU") { bad.addIfNotAlreadyThere ("an audio track that isn't a sequence"); continue; }
            for (auto c : f.refs (seg, "OMFI:SEQU:Components"))
            {
                const auto cls = f.classOf (c);
                if (! f.has (c, "OMFI:CPNT:Length")) bad.addIfNotAlreadyThere (cls + " without a length");
                if (cls == "SCLP") checkClip (c);
                else if (cls == "TRAN")
                {
                    if (f.effectId (f.ref (c, "OMFI:TRAN:Effect")) != "omfi:effect:SimpleMonoAudioDissolve") bad.addIfNotAlreadyThere ("a transition that isn't a dissolve");
                }
                else if (cls == "NEST")
                {
                    const auto slots = f.refs (c, "OMFI:NEST:Slots");
                    if (slots.size() != 2 || f.classOf (slots[0]) != "SCLP" || f.classOf (slots[1]) != "EFFE") { bad.addIfNotAlreadyThere ("a nested scope not (clip, effect)"); continue; }
                    checkClip (slots[0]);
                    bool level = false;
                    for (auto s : f.refs (slots[1], "OMFI:EFFE:EffectSlots"))
                        if (f.integer (s, "OMFI:ESLT:ArgID") == 1)
                            level = f.classOf (f.ref (s, "OMFI:ESLT:ArgValue")) == "CVAL" || f.classOf (f.ref (s, "OMFI:ESLT:ArgValue")) == "VVAL";
                    if (! level || f.effectId (slots[1]) != "omfi:effect:MonoAudioGain") bad.addIfNotAlreadyThere ("a gain effect without a level");
                }
                else if (cls != "FILL") bad.addIfNotAlreadyThere ("a " + cls + " in a sequence");
            }
        }
        if (audio == 0) bad.add ("no audio tracks");
        return bad;
    }

    inline tonkori::exchange::AafExportOptions omfOptions (te::Edit& edit, const juce::File& dest, bool embed)
    {
        auto o = aafexport::optionsFor (edit, dest, embed);
        o.format = tonkori::exchange::AafExportOptions::Format::omf;
        return o;
    }

    /** The session read back from the OMF: what OMF carries survives exactly, what it doesn't is as documented. */
    inline void compareOmf (te::Edit& original, te::Edit& back, const tonkori::exchange::AafReport& ir, const juce::String& label)
    {
        using namespace aafexport;
        juce::StringArray bad;
        auto tracks = te::getAudioTracks (back);
        juce::StringArray names;
        for (auto* t : tracks) names.add (t->getName());
        const juce::StringArray want { "Dialog", "Music.L", "Music.R", "Music (2).L", "Music (2).R", "FX" };
        if (names != want) bad.add ("tracks " + names.joinIntoString (", "));
        if (! ir.notes.isEmpty()) bad.add ("import notes: " + ir.notes.joinIntoString ("; "));
        // OMF's fade types: S-curves come back equal-power, exponential fades as dB-linear; crossfades are linear dissolves
        auto expected = [] (const tonkori::FadeSpec& s, bool crossfade)
        {
            if (crossfade) return juce::String ("linear");
            if (s.shape == tonkori::FadeSpec::Shape::sCurve) return tonkori::FadeSpec::fromString ("equalPower").toString();
            if (s.shape == tonkori::FadeSpec::Shape::exponential) return tonkori::FadeSpec::fromString ("dBLinear -60").toString();
            return s.toString();
        };
        if (bad.isEmpty())
        {
            auto o = te::getAudioTracks (original);
            struct Want { int track; int origTrack; int origClip; bool xin, xout; };
            const Want map[] { { 0, 0, 0, false, true }, { 0, 0, 1, true, false }, { 0, 0, 2, false, false }, { 1, 1, 0, false, false }, { 1, 1, 2, false, false },
                               { 2, 1, 0, false, false }, { 2, 1, 2, false, false }, { 3, 1, 1, false, false }, { 4, 1, 1, false, false }, { 5, 2, 1, false, false } };
            std::map<int, int> seen;
            for (auto& w : map)
            {
                auto bc = clipsOf (*tracks[w.track]);
                auto oc = clipsOf (*o[w.origTrack]);
                const int i = seen[w.track]++;
                if (i >= (int) bc.size()) { bad.add (names[w.track] + ": missing clip " + juce::String (i + 1)); continue; }
                auto* b = bc[(size_t) i];
                auto* c = oc[(size_t) w.origClip];
                const auto bp = b->getPosition(), cp = c->getPosition();
                auto same = [&] (const char* what, double x, double y, juce::int64 tol)
                {
                    if (std::abs (smp (x) - smp (y)) > tol) bad.add (names[w.track] + " clip " + juce::String (i + 1) + " " + what + " " + juce::String (smp (x)) + " vs " + juce::String (smp (y)));
                };
                same ("start", bp.getStart().inSeconds(), cp.getStart().inSeconds(), 0);
                same ("length", bp.getLength().inSeconds(), cp.getLength().inSeconds(), 0);
                same ("offset", bp.getOffset().inSeconds(), cp.getOffset().inSeconds(), 0);
                for (bool in : { true, false })
                {
                    const auto eb = tonkori::fades::effective (*b, in), ec = tonkori::fades::effective (*c, in);
                    same (in ? "fade in" : "fade out", eb.first.inSeconds(), ec.first.inSeconds(), 1);
                    if (ec.first.inSeconds() > 0 && eb.second.toString() != expected (ec.second, in ? w.xin : w.xout))
                        bad.add (names[w.track] + " clip " + juce::String (i + 1) + (in ? " fade-in" : " fade-out") + " curve " + eb.second.toString() + " vs " + ec.second.toString());
                }
                if (std::abs (b->getGainDB() - c->getGainDB()) > 0.001f) bad.add (names[w.track] + " clip gain " + juce::String (b->getGainDB()));
                if (b->isMuted()) bad.add (names[w.track] + " clip mute");
                const auto lb = tonkori::gainline::getPoints (*b), lc = tonkori::gainline::getPoints (*c);
                if (lb.empty() != lc.empty()) bad.add (names[w.track] + " gain line missing");
                else if (! lc.empty())
                    for (double t = cp.getOffset().inSeconds(); t <= cp.getOffset().inSeconds() + cp.getLength().inSeconds(); t += 0.01)
                        if (std::abs (tonkori::gainline::dbAt (lb, t) - tonkori::gainline::dbAt (lc, t)) > 0.01)
                        { bad.add (names[w.track] + " gain line at " + juce::String (t, 2) + " s: " + juce::String (tonkori::gainline::dbAt (lb, t), 3) + " dB"); break; }
            }
            for (int k = 0; k < 6; ++k)
                if ((int) clipsOf (*tracks[k]).size() != seen[k]) bad.add (names[k] + " has " + juce::String ((int) clipsOf (*tracks[k]).size()) + " clips");

            // OMF has no track level or pan: unity, and the .L/.R pairs left and right
            auto sides = [] (te::AudioTrack& t)
            {
                float l = 0, r = 0;
                auto* vp = t.getVolumePlugin();
                te::getGainsFromVolumeFaderPositionAndPan (vp->getSliderPos(), vp->getPan(), vp->getPanLaw(), l, r);
                return std::pair<float, float> { l, r };
            };
            auto near = [] (float x, float y) { return std::abs (x - y) < 1.0e-5f; };
            const auto d = sides (*tracks[0]), ml = sides (*tracks[1]), mr = sides (*tracks[2]);
            if (! near (d.first, d.second)) bad.add ("Dialog panned");
            if (! near (ml.first, 1.0f) || ! near (ml.second, 0.0f)) bad.add ("Music.L plays " + juce::String (ml.first) + "/" + juce::String (ml.second));
            if (! near (mr.first, 0.0f) || ! near (mr.second, 1.0f)) bad.add ("Music.R plays " + juce::String (mr.first) + "/" + juce::String (mr.second));
            if (tonkori::tc::rateIndex (back) != tonkori::tc::r2997df || std::abs (tonkori::tc::startSeconds (back) - tonkori::tc::startSeconds (original)) > 1.0e-6)
                bad.add ("timecode " + juce::String (tonkori::tc::rateOf (back).name) + " " + juce::String (tonkori::tc::startSeconds (back), 6));
        }
        check (bad.isEmpty(), "OMF export " + label + ": read back, every track, clip (position, length and source offset to the sample), fade and its "
                               "OMF type, crossfade, clip gain, gain line and the 29.97 DF timecode match; .L/.R pairs come back left and right"
                              + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ").substring (0, 700)));
    }

    inline void omfExchangeTests (te::Engine& engine, const juce::File& dir)
    {
        using namespace aafexport;
        const auto root = dir.getChildFile ("omf");
        root.deleteRecursively();
        const auto src = makeSources (root.getChildFile ("sources"));
        auto session = makeSession (engine, root.getChildFile ("Session.tracktionedit"), src);
        const auto outDir = root.getChildFile ("out");
        outDir.createDirectory();

        // 1. Linked
        const auto linked = outDir.getChildFile ("Session.omf");
        tonkori::exchange::AafExporter ex (*session, omfOptions (*session, linked, false));
        const bool ok = ex.run();
        const auto& r = ex.getReport();
        const auto notes = r.notes.joinIntoString (" | ");
        check (ok && r.tracks == 3 && r.aafTracks == 6 && r.clips == 7 && r.crossfades == 1 && r.fades == 3 && r.clipGains == 1 && r.gainLines == 1
                 && r.mutedClips == 1 && r.mediaFiles == 5 && r.offline == 0 && r.clippedSamples == 0
                 && notes.contains ("3 tracks have volume, pan or mute") && notes.contains ("1 muted clip was left out") && notes.contains ("2 markers aren't")
                 && notes.contains ("1 crossfade is written as OMF dissolves") && notes.contains ("1 clip has S-curve fades") && notes.contains (".L/.R"),
               "OMF export: 3 tracks as 6 OMF tracks, 7 clips (the muted one left out), 1 crossfade, 3 fades, clip gain, a gain line, 5 media files, "
               "and a note for each thing OMF can't carry: " + (ok ? r.summary() + " | " + notes : r.error));
        {
            double a = 0, b = 0;
            const auto c = readAll (src.floatC, a), cm = readAll (r.mediaFolder.getChildFile ("Room Tone.wav"), b);
            const auto t = readAll (src.toneA, a), tm = readAll (r.mediaFolder.getChildFile ("Dialog Take 1.wav"), b);
            std::unique_ptr<juce::AudioFormatReader> rd (juce::WavAudioFormat().createReaderFor (new juce::FileInputStream (r.mediaFolder.getChildFile ("Room Tone.wav")), true));
            check (peakDiff (t, tm) == 0.0f && peakDiff (c, cm) < 1.5e-7f && rd != nullptr && rd->bitsPerSample == 24 && ! rd->usesFloatingPointData,
                   "OMF export media: 24-bit WAV, the 24-bit source bit for bit, the float source rounded to 24-bit (peak error "
                   + juce::String (juce::Decibels::gainToDecibels (peakDiff (c, cm), -200.0f), 1) + " dBFS)");
        }
        const auto rules = loaderRules (linked, false);
        check (rules.isEmpty(), "OMF export (linked): the structure REAPER's and Ardour's OMF loader reads" + (rules.isEmpty() ? juce::String() : ": " + rules.joinIntoString ("; ")));
        {
            auto back = aaftest::freshEdit (engine, root.getChildFile ("Back linked.tracktionedit"));
            tonkori::exchange::AafOptions io;
            io.mediaFolder = root.getChildFile ("linked import media");
            const auto ir = tonkori::exchange::importOmf (*back, linked, io);
            check (ir.ok && ir.clips == 10 && ir.offline == 0 && ir.extracted == 0 && ir.crossfades == 1,
                   "OMF export (linked): imports with all media found, 10 clips: " + (ir.ok ? ir.summary() : ir.error)
                   + (ir.notes.isEmpty() ? juce::String() : " | " + ir.notes.joinIntoString ("; ")));
            if (ir.ok) compareOmf (*session, *back, ir, "(linked)");
        }

        // 2. Embedded
        const auto embedded = outDir.getChildFile ("Embedded.omf");
        {
            tonkori::exchange::AafExporter ee (*session, omfOptions (*session, embedded, true));
            const bool eok = ee.run();
            const bool clean = ! outDir.getChildFile ("Embedded Media").exists() && ! outDir.getChildFile (".Embedded media (writing)").exists();
            check (eok && ee.getReport().mediaFiles == 5 && clean && embedded.getSize() > 48000 * 6 * 3 * 2,
                   "OMF export (embedded): the media goes inside the OMF (" + juce::File::descriptionOfSizeInBytes (embedded.getSize()) + "), nothing left beside it"
                   + (eok ? juce::String() : ": " + ee.getReport().error));
            const auto erules = loaderRules (embedded, true);
            check (erules.isEmpty(), "OMF export (embedded): the structure REAPER's and Ardour's OMF loader reads, each WAV whole in one piece"
                                     + (erules.isEmpty() ? juce::String() : ": " + erules.joinIntoString ("; ")));
            auto back = aaftest::freshEdit (engine, root.getChildFile ("Back embedded.tracktionedit"));
            tonkori::exchange::AafOptions io;
            io.mediaFolder = root.getChildFile ("embedded import media");
            const auto ir = tonkori::exchange::importOmf (*back, embedded, io);
            double a = 0, b = 0;
            const auto orig = readAll (r.mediaFolder.getChildFile ("Music Stem.R.wav"), a), ext = readAll (io.mediaFolder.getChildFile ("Music Stem.R.wav"), b);
            check (ir.ok && ir.clips == 10 && ir.offline == 0 && ir.extracted == 5 && peakDiff (orig, ext) == 0.0f,
                   "OMF export (embedded): all 5 media files extracted, identical to the linked export's: " + (ir.ok ? ir.summary() : ir.error));
            if (ir.ok) compareOmf (*session, *back, ir, "(embedded)");
        }

        // 3. Null test: a session with only what OMF carries (no track level, pan or mute; fade
        //    types OMF has; linear crossfades) renders the same from the OMF
        {
            auto plain = makeSession (engine, root.getChildFile ("Plain.tracktionedit"), src);
            for (auto* t : te::getAudioTracks (*plain))
            {
                t->getVolumePlugin()->setVolumeDb (0.0f);
                t->getVolumePlugin()->setPan (0.0f);
                t->setMute (false);
            }
            auto d = clipsOf (*te::getAudioTracks (*plain)[0]);
            tonkori::fades::setSpec (*d[0], false, tonkori::FadeSpec::fromString ("linear"));
            tonkori::fades::setSpec (*d[1], true, tonkori::FadeSpec::fromString ("linear"));
            auto m = clipsOf (*te::getAudioTracks (*plain)[1]);
            tonkori::fades::setSpec (*m[0], true, tonkori::FadeSpec::fromString ("equalPower"));
            tonkori::fades::setSpec (*m[0], false, tonkori::FadeSpec::fromString ("dBLinear -60"));
            // the 44.1 kHz clip goes: the session plays it through the engine's real-time resampler,
            // the export converts it with the polyphase one (its conversion is checked with AAF export)
            clipsOf (*te::getAudioTracks (*plain)[2])[1]->removeFromParent();
            const auto mix = renderEdit (engine, *plain, root.getChildFile ("mix plain.wav"), 48000.0, 6.0);
            const auto dest = outDir.getChildFile ("Plain.omf");
            tonkori::exchange::AafExporter pe (*plain, omfOptions (*plain, dest, true));
            pe.run();
            auto back = aaftest::freshEdit (engine, root.getChildFile ("Back plain.tracktionedit"));
            tonkori::exchange::AafOptions io;
            io.mediaFolder = root.getChildFile ("plain import media");
            const auto ir = tonkori::exchange::importOmf (*back, dest, io);
            const auto mixBack = renderEdit (engine, *back, root.getChildFile ("mix plain back.wav"), 48000.0, 6.0);
            const auto diff = peakDiff (mix, mixBack);
            check (ir.ok && mix.getNumSamples() > 0 && diff < 1.0e-5f,
                   "OMF export null test: the mix rendered from the OMF matches the session's (residual "
                   + juce::String (juce::Decibels::gainToDecibels (diff, -200.0f), 1) + " dBFS)" + (diff < 1.0e-5f ? juce::String() : whereDiffers (mix, mixBack)));
        }

        // 4. Missing media: exported offline, imported in place, offline
        {
            auto e = aaftest::freshEdit (engine, root.getChildFile ("Offline.tracktionedit"));
            add (*track (*e, "Gone"), src.missing, 1.0, 2.0, 0.5);
            add (*track (*e, "Here"), src.toneA, 1.0, 1.0, 0.0);
            const auto dest = outDir.getChildFile ("Offline.omf");
            tonkori::exchange::AafExporter oe (*e, omfOptions (*e, dest, true));
            const bool ook = oe.run();
            auto back = aaftest::freshEdit (engine, root.getChildFile ("Back offline.tracktionedit"));
            tonkori::exchange::AafOptions io;
            io.mediaFolder = root.getChildFile ("offline import media");
            const auto ir = tonkori::exchange::importOmf (*back, dest, io);
            bool placed = false;
            for (auto* t : te::getAudioTracks (*back))
                for (auto* c : clipsOf (*t))
                    if (t->getName() == "Gone" && smp (c->getPosition().getStart().inSeconds()) == smp (1.0) && smp (c->getPosition().getLength().inSeconds()) == smp (2.0)
                        && smp (c->getPosition().getOffset().inSeconds()) == smp (0.5))
                        placed = true;
            check (ook && oe.getReport().offline == 1 && ir.ok && ir.clips == 2 && ir.offline == 1 && placed,
                   "OMF export: a clip whose media is missing is exported offline and imports in place, offline (" + oe.getReport().summary() + "; " + ir.summary() + ")");
        }

        // 5. Cancelling leaves nothing behind
        {
            const auto dest = outDir.getChildFile ("Cancelled.omf");
            tonkori::exchange::AafExporter ce (*session, omfOptions (*session, dest, true));
            const bool cok = ce.run ([] (double p) { return p < 0.7; });
            check (! cok && ce.getReport().error == "cancelled" && ! dest.exists() && ! outDir.getChildFile (".Cancelled.omf.part").exists()
                     && ! outDir.getChildFile (".Cancelled media (writing)").exists(),
                   "OMF export: cancelling while embedding removes everything it wrote");
        }

        // 6. Damaged OMF files are read or refused, never crash
        {
            auto e = aaftest::freshEdit (engine, root.getChildFile ("Small.tracktionedit"));
            auto* c = add (*track (*e, "A"), src.rate441, 0.5, 0.2, 0.1);
            c->setGainDB (-3.0f);
            tonkori::gainline::setPoints (*c, { { 0.15, -6.0 }, { 0.25, 0.0 } });
            add (*track (*e, "A"), src.toneA, 0.8, 0.1, 0.0);
            const auto small = outDir.getChildFile ("Small.omf");
            tonkori::exchange::AafExporter se (*e, omfOptions (*e, small, true));
            se.run();
            juce::MemoryBlock good;
            small.loadFileAsData (good);
            juce::Random rng (7);
            int read = 0;
            const auto* gd = static_cast<const uint8_t*> (good.getData());
            const auto gn = good.getSize();
            const size_t tocStart = (size_t) gd[gn - 8] | ((size_t) gd[gn - 7] << 8) | ((size_t) gd[gn - 6] << 16) | ((size_t) gd[gn - 5] << 24);
            for (int k = 0; k < 600; ++k)
            {
                juce::MemoryBlock bad (good);
                auto* p = static_cast<uint8_t*> (bad.getData());
                for (int h = 0; h < 1 + rng.nextInt (8); ++h)
                {
                    // mostly the table of contents (offsets, lengths, references), sometimes anywhere
                    const auto at = k % 4 == 0 ? (size_t) rng.nextInt ((int) gn) : tocStart + (size_t) rng.nextInt ((int) (gn - tocStart));
                    p[at] = k % 3 == 0 ? (uint8_t) (p[at] ^ (1 << rng.nextInt (8))) : (uint8_t) rng.nextInt (256);
                }
                if (k % 50 == 49) bad.setSize ((size_t) rng.nextInt ((int) gn));
                const auto g = outDir.getChildFile ("Damaged.omf");
                g.replaceWithData (bad.getData(), bad.getSize());
                tonkori::exchange::AafOptions io;
                io.mediaFolder = outDir.getChildFile ("damaged media");
                tonkori::exchange::OmfImporter imp (g, io);
                if (imp.prepare()) ++read;
                tonkori::exchange::inspectOmf (g);
                io.mediaFolder.deleteRecursively();
            }
            check (true, "OMF import: 600 damaged files read or refused without crashing (" + juce::String (read) + " still read)");
        }
    }
}

