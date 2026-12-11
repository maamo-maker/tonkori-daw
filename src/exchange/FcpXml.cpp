#include "FcpXml.h"

namespace tonkori::exchange::fcpxml
{
namespace
{
    juce::XmlElement* text (juce::XmlElement& parent, const juce::String& name, const juce::String& value)
    {
        auto* e = parent.createNewChildElement (name);
        e->addTextElement (value);
        return e;
    }

    juce::String textOf (const juce::XmlElement* e, const juce::String& name)
    {
        if (e == nullptr) return {};
        if (auto* c = e->getChildByName (name)) return c->getAllSubText().trim();
        return {};
    }

    juce::int64 intOf (const juce::XmlElement* e, const juce::String& name, juce::int64 fallback)
    {
        const auto s = textOf (e, name);
        return s.isNotEmpty() ? s.getLargeIntValue() : fallback;
    }

    void addRate (juce::XmlElement& parent, const tc::Rate& r)
    {
        auto* rate = parent.createNewChildElement ("rate");
        text (*rate, "timebase", juce::String (r.nominal));
        text (*rate, "ntsc", r.den == 1001 ? "TRUE" : "FALSE");
    }

    juce::XmlElement* findFirst (juce::XmlElement& e, const juce::String& name)
    {
        if (e.hasTagName (name)) return &e;
        for (auto* c : e.getChildIterator())
            if (auto* f = findFirst (*c, name)) return f;
        return nullptr;
    }

    juce::String effectFor (const juce::String& shape, juce::String& name)
    {
        const bool linear = shape.startsWithIgnoreCase ("linear");
        name = linear ? "Cross Fade (0dB)" : "Cross Fade (+3dB)";
        return linear ? "KGAudioTransCrossFade0dB" : "KGAudioTransCrossFade3dB";
    }

    juce::String shapeForEffect (const juce::String& id)
    {
        return id.containsIgnoreCase ("0dB") ? "linear" : "equalPower";
    }

    double gainToDb (double g) { return g > 1.0e-7 ? 20.0 * std::log10 (g) : -144.0; }

    //==============================================================================
    // FCPXML rational time
    juce::String rt (juce::int64 samples, int sr)
    {
        if (samples == 0) return "0s";
        if (samples % sr == 0) return juce::String (samples / sr) + "s";
        juce::int64 a = std::abs (samples), b = sr;
        while (b != 0) { const auto t = a % b; a = b; b = t; }
        return juce::String (samples / a) + "/" + juce::String (sr / a) + "s";
    }

    /** "1001/30000s", "5s", "0s" -> samples at sr (nearest). */
    juce::int64 parseTime (juce::String s, int sr)
    {
        s = s.trim();
        if (s.endsWithChar ('s')) s = s.dropLastCharacters (1);
        if (s.isEmpty()) return 0;
        juce::int64 n = 0, d = 1;
        if (s.containsChar ('/')) { n = s.upToFirstOccurrenceOf ("/", false, false).getLargeIntValue(); d = s.fromFirstOccurrenceOf ("/", false, false).getLargeIntValue(); }
        else if (s.containsChar ('.')) return (juce::int64) std::llround (s.getDoubleValue() * sr);
        else n = s.getLargeIntValue();
        if (d <= 0) return 0;
        if (std::abs (n) < (juce::int64) 4.0e13)
        {
            const juce::int64 a = n * sr * 2 + (n >= 0 ? d : -d), b = 2 * d;
            return a / b;
        }
        return (juce::int64) std::llround ((double) n * sr / (double) d);
    }

    /** "1001/30000s" -> frames per second */
    double fpsOf (const juce::String& frameDuration)
    {
        auto s = frameDuration.trim();
        if (s.endsWithChar ('s')) s = s.dropLastCharacters (1);
        if (! s.containsChar ('/')) return s.getDoubleValue() > 0 ? 1.0 / s.getDoubleValue() : 25.0;
        const double n = s.upToFirstOccurrenceOf ("/", false, false).getDoubleValue(), d = s.fromFirstOccurrenceOf ("/", false, false).getDoubleValue();
        return n > 0 ? d / n : 25.0;
    }
}

juce::String kindOf (const juce::String& xml)
{
    const auto head = xml.substring (0, 4000);
    if (head.contains ("<fcpxml")) return "fcpxml";
    if (head.contains ("<xmeml")) return "xmeml";
    return {};
}

//==============================================================================
juce::String writeXmeml (const tl::Timeline& t, const WriteOptions& o, tl::Report& report)
{
    report.format = "Final Cut XML (FCP 7)";
    const auto& r = t.rate();
    const tl::Clock clock (t.sampleRate, r);
    const auto f0 = clock.nearestFrame (t.startSamples);
    auto recF = [&] (juce::int64 rel) { return clock.nearestFrame (t.startSamples + rel) - f0; };
    auto srcF = [&] (juce::int64 offset) { return clock.nearestFrame (offset); };
    if (clock.frameStart (f0) != t.startSamples) report.note ("The session's start timecode isn't on a frame: the sequence starts on the nearest one");

    std::set<const tl::Clip*> moved;
    auto noteMove = [&] (const tl::Clip* c, juce::int64 abs)
    {
        const auto d = std::abs (clock.frameStart (clock.nearestFrame (abs)) - abs);
        if (d > 0) { moved.insert (c); report.mostMoved = juce::jmax (report.mostMoved, d); }
    };

    juce::XmlElement root ("xmeml");
    root.setAttribute ("version", 5);
    auto* seq = root.createNewChildElement ("sequence");
    seq->setAttribute ("id", "sequence-1");
    text (*seq, "name", tl::plain (o.title.isNotEmpty() ? o.title : t.title));
    auto* durationEl = text (*seq, "duration", "0");
    addRate (*seq, r);
    auto* tcEl = seq->createNewChildElement ("timecode");
    addRate (*tcEl, r);
    text (*tcEl, "string", tc::toString (f0, r));
    text (*tcEl, "frame", juce::String (f0));
    text (*tcEl, "displayformat", r.drop ? "DF" : "NDF");

    auto* media = seq->createNewChildElement ("media");
    {
        auto* video = media->createNewChildElement ("video");
        auto* sc = video->createNewChildElement ("format")->createNewChildElement ("samplecharacteristics");
        addRate (*sc, r);
        text (*sc, "width", "1920");
        text (*sc, "height", "1080");
    }
    auto* audio = media->createNewChildElement ("audio");
    text (*audio, "numOutputChannels", "2");
    {
        auto* sc = audio->createNewChildElement ("format")->createNewChildElement ("samplecharacteristics");
        text (*sc, "depth", "24");
        text (*sc, "samplerate", juce::String (t.sampleRate));
    }

    std::map<juce::String, juce::String> fileIds;
    int clipNo = 0, transNo = 0, lostFades = 0;
    juce::int64 seqEnd = 0;

    auto addTransition = [&] (juce::XmlElement& track, juce::int64 start, juce::int64 end, const juce::String& alignment, const juce::String& shape)
    {
        auto* ti = track.createNewChildElement ("transitionitem");
        ti->setAttribute ("id", "transitionitem-" + juce::String (++transNo));
        text (*ti, "start", juce::String (start));
        text (*ti, "end", juce::String (end));
        text (*ti, "alignment", alignment);
        addRate (*ti, r);
        auto* fx = ti->createNewChildElement ("effect");
        juce::String name;
        const auto id = effectFor (shape, name);
        text (*fx, "name", name);
        text (*fx, "effectid", id);
        text (*fx, "effectcategory", "audiotransition");
        text (*fx, "effecttype", "transition");
        text (*fx, "mediatype", "audio");
    };

    for (auto& tr : t.tracks)
    {
        auto lanes = tl::lanesOf (tr);
        if (! lanes.empty()) ++report.tracks;
        for (size_t l = 0; l < lanes.size(); ++l)
        {
            auto* track = audio->createNewChildElement ("track");
            track->setAttribute ("MZ.TrackName", tl::plain (tr.name) + (l > 0 ? " (" + juce::String ((int) l + 1) + ")" : juce::String()));
            track->setAttribute ("premiereTrackType", tr.channels >= 2 ? "Stereo" : "Mono");
            const auto& lane = lanes[l];
            for (size_t i = 0; i < lane.size(); ++i)
            {
                const auto& c = *lane[i].clip;
                const bool xOut = i + 1 < lane.size() && lane[i + 1].crossfadeIn;
                const auto s = recF (c.start), e = recF (c.end());
                noteMove (&c, t.startSamples + c.start);
                noteMove (&c, t.startSamples + c.end());
                noteMove (&c, c.offset);                                 // the source in counts in frames too

                // transitions before the clip
                bool headTransition = false;
                if (lane[i].crossfadeIn)
                {
                    const auto pe = recF (lane[i - 1].clip->end());
                    if (pe > s) { addTransition (*track, s, pe, "start", c.fadeIn.shape); headTransition = true; ++report.crossfades; }
                    else ++lostFades;
                }
                else if (c.fadeIn.length > 0)
                {
                    const auto fe = recF (c.start + c.fadeIn.length);
                    if (fe > s) { addTransition (*track, s, fe, "start-black", c.fadeIn.shape); headTransition = true; ++report.fades; }
                    else ++lostFades;
                }
                // the clip's out edit: where the next clip's crossfade starts, else its end
                const auto editOut = xOut ? recF (lane[i + 1].clip->start) : e;
                bool tailTransition = xOut && recF (c.end()) > editOut;
                const auto fadeOutStart = recF (c.end() - c.fadeOut.length);
                const bool fadeOut = ! xOut && c.fadeOut.length > 0 && e > fadeOutStart;
                if (! xOut && c.fadeOut.length > 0 && ! fadeOut) ++lostFades;
                tailTransition = tailTransition || fadeOut;

                auto* ci = track->createNewChildElement ("clipitem");
                ci->setAttribute ("id", "clipitem-" + juce::String (++clipNo));
                text (*ci, "name", tl::plain (c.name));
                text (*ci, "enabled", c.muted ? "FALSE" : "TRUE");
                const auto info = o.fileInfo ? o.fileInfo (c.file) : std::pair<int, juce::int64> { 1, c.offset + c.length };
                const auto mediaFrames = juce::jmax ((juce::int64) 1, clock.frameOf (juce::jmax (info.second, c.offset + c.length) - 1) + 1);
                text (*ci, "duration", juce::String (mediaFrames));
                addRate (*ci, r);
                text (*ci, "start", juce::String (headTransition ? -1 : s));
                text (*ci, "end", juce::String (tailTransition ? -1 : e));
                const auto in = srcF (c.offset);
                text (*ci, "in", juce::String (in));
                text (*ci, "out", juce::String (in + ((tailTransition && ! fadeOut) ? editOut : e) - s));

                const auto key = c.file.getFullPathName();
                auto* fileEl = ci->createNewChildElement ("file");
                if (fileIds.count (key) == 0)
                {
                    fileIds[key] = "file-" + juce::String ((int) fileIds.size() + 1);
                    fileEl->setAttribute ("id", fileIds[key]);
                    text (*fileEl, "name", tl::plain (c.file.getFileName().isNotEmpty() ? c.file.getFileName() : c.sourceName));
                    text (*fileEl, "pathurl", tl::fileUrl (c.file));
                    addRate (*fileEl, r);
                    text (*fileEl, "duration", juce::String (mediaFrames));
                    auto* fa = fileEl->createNewChildElement ("media")->createNewChildElement ("audio");
                    auto* sc = fa->createNewChildElement ("samplecharacteristics");
                    text (*sc, "depth", "24");
                    text (*sc, "samplerate", juce::String (t.sampleRate));
                    text (*fa, "channelcount", juce::String (juce::jmax (1, info.first)));
                }
                else fileEl->setAttribute ("id", fileIds[key]);

                auto* st = ci->createNewChildElement ("sourcetrack");
                text (*st, "mediatype", "audio");
                text (*st, "trackindex", juce::String (c.channels.size() == 1 ? c.channels[0] + 1 : 1));
                if (c.channels.size() > 1) report.note ("Clips that play some channels of a multichannel file play all of them in an FCP 7 XML");

                if (std::abs (c.gainDb) > 0.005)
                {
                    auto* fx = ci->createNewChildElement ("filter")->createNewChildElement ("effect");
                    text (*fx, "name", "Audio Levels");
                    text (*fx, "effectid", "audiolevels");
                    text (*fx, "effectcategory", "audiolevels");
                    text (*fx, "effecttype", "audiolevels");
                    text (*fx, "mediatype", "audio");
                    auto* p = fx->createNewChildElement ("parameter");
                    text (*p, "parameterid", "level");
                    text (*p, "name", "Level");
                    text (*p, "valuemin", "0");
                    text (*p, "valuemax", "3.98109");
                    text (*p, "value", juce::String (juce::Decibels::decibelsToGain (c.gainDb, -1000.0), 6));
                }
                ++report.clips;
                seqEnd = juce::jmax (seqEnd, e);

                if (fadeOut) { addTransition (*track, fadeOutStart, e, "end-black", c.fadeOut.shape); ++report.fades; }
            }
        }
    }
    durationEl->deleteAllTextElements();
    durationEl->addTextElement (juce::String (seqEnd));

    for (auto& m : t.markers)
    {
        auto* mk = seq->createNewChildElement ("marker");
        text (*mk, "name", tl::plain (m.name));
        text (*mk, "comment", "");
        const auto in = recF (m.position);
        text (*mk, "in", juce::String (in));
        text (*mk, "out", m.length > 0 ? juce::String (recF (m.position + m.length)) : juce::String ("-1"));
        ++report.markers;
    }

    report.movedToFrames = (int) moved.size();
    if (report.movedToFrames > 0)
        report.note (juce::String (report.movedToFrames) + " clip" + (report.movedToFrames == 1 ? " wasn't" : "s weren't") + " on a frame boundary and moved to the nearest frame (by up to "
                     + juce::String (report.mostMoved) + " samples): FCP 7 XML counts in frames (FCPXML keeps them exact)");
    if (lostFades > 0) report.note (juce::String (lostFades) + " fade" + (lostFades == 1 ? " is" : "s are") + " shorter than a frame and became a cut");
    report.ok = true;
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE xmeml>\n" + root.toString (juce::XmlElement::TextFormat().withoutHeader());
}

//==============================================================================
juce::String writeFcpxml (const tl::Timeline& t, const WriteOptions& o, tl::Report& report)
{
    report.format = "FCPXML";
    const int sr = t.sampleRate;
    const auto& r = t.rate();
    const tl::Clock clock (sr, r);

    juce::XmlElement root ("fcpxml");
    root.setAttribute ("version", "1.10");
    auto* res = root.createNewChildElement ("resources");
    auto* fmt = res->createNewChildElement ("format");
    fmt->setAttribute ("id", "r1");
    fmt->setAttribute ("frameDuration", juce::String (r.den) + "/" + juce::String (r.num) + "s");
    fmt->setAttribute ("width", 1920);
    fmt->setAttribute ("height", 1080);

    std::map<juce::String, juce::String> assets;
    auto assetFor = [&] (const tl::Clip& c)
    {
        const auto key = c.file.getFullPathName();
        if (auto it = assets.find (key); it != assets.end()) return it->second;
        const auto id = "r" + juce::String ((int) assets.size() + 2);
        const auto info = o.fileInfo ? o.fileInfo (c.file) : std::pair<int, juce::int64> { 1, c.offset + c.length };
        auto* a = res->createNewChildElement ("asset");
        a->setAttribute ("id", id);
        a->setAttribute ("name", tl::plain (c.file.getFileNameWithoutExtension().isNotEmpty() ? c.file.getFileNameWithoutExtension() : c.sourceName));
        a->setAttribute ("start", "0s");
        a->setAttribute ("duration", rt (juce::jmax (info.second, c.offset + c.length), sr));
        a->setAttribute ("hasAudio", "1");
        a->setAttribute ("audioSources", "1");
        a->setAttribute ("audioChannels", juce::jmax (1, info.first));
        a->setAttribute ("audioRate", sr);
        auto* rep = a->createNewChildElement ("media-rep");
        rep->setAttribute ("kind", "original-media");
        rep->setAttribute ("src", tl::fileUrl (c.file, false));
        assets[key] = id;
        return id;
    };

    auto* project = root.createNewChildElement ("library")->createNewChildElement ("event");
    project->setAttribute ("name", "Tonkori DAW");
    project = project->createNewChildElement ("project");
    project->setAttribute ("name", tl::plain (o.title.isNotEmpty() ? o.title : t.title));
    auto* seq = project->createNewChildElement ("sequence");
    seq->setAttribute ("format", "r1");
    // the sequence starts on a frame (FCP's timecode counts frames); clips keep their exact place
    const auto f0 = clock.frameOf (t.startSamples);
    const auto tcStart = clock.frameStart (f0);
    const auto lead = t.startSamples - tcStart;
    seq->setAttribute ("tcStart", rt (tcStart, sr));
    seq->setAttribute ("tcFormat", r.drop ? "DF" : "NDF");
    seq->setAttribute ("audioLayout", "stereo");
    seq->setAttribute ("audioRate", sr % 1000 == 0 ? juce::String (sr / 1000) + "k" : juce::String (sr / 1000.0, 1) + "k");
    auto* spine = seq->createNewChildElement ("spine");
    auto* gap = spine->createNewChildElement ("gap");
    gap->setAttribute ("name", "Gap");
    gap->setAttribute ("offset", rt (tcStart, sr));
    gap->setAttribute ("start", rt (tcStart, sr));

    juce::int64 end = 0;
    int lane = 0;
    for (auto& tr : t.tracks)
    {
        auto lanes = tl::lanesOf (tr);
        if (! lanes.empty()) ++report.tracks;
        for (size_t l = 0; l < lanes.size(); ++l)
        {
            --lane;
            for (auto& lc : lanes[l])
            {
                const auto& c = *lc.clip;
                auto* ac = gap->createNewChildElement ("asset-clip");
                ac->setAttribute ("ref", assetFor (c));
                ac->setAttribute ("lane", lane);
                ac->setAttribute ("offset", rt (tcStart + lead + c.start, sr));
                ac->setAttribute ("name", tl::plain (c.name));
                ac->setAttribute ("start", rt (c.offset, sr));
                ac->setAttribute ("duration", rt (c.length, sr));
                ac->setAttribute ("audioRole", "dialogue");
                if (c.muted) ac->setAttribute ("enabled", "0");
                text (*ac, "note", "Track: " + tl::plain (tr.name) + (l > 0 ? " (" + juce::String ((int) l + 1) + ")" : juce::String()));
                if (! c.channels.empty())
                {
                    juce::StringArray chs;
                    for (auto ch : c.channels) chs.add (juce::String (ch + 1));
                    auto* acs = ac->createNewChildElement ("audio-channel-source");
                    acs->setAttribute ("srcCh", chs.joinIntoString (", "));
                }
                if (std::abs (c.gainDb) > 0.005 || c.fadeIn.length > 0 || c.fadeOut.length > 0)
                {
                    auto* av = ac->createNewChildElement ("adjust-volume");
                    av->setAttribute ("amount", juce::String (c.gainDb, 2) + "dB");
                    if (c.fadeIn.length > 0 || c.fadeOut.length > 0)
                    {
                        auto* p = av->createNewChildElement ("param");
                        p->setAttribute ("name", "amount");
                        auto typeFor = [] (const juce::String& shape, bool in)
                        {
                            return shape.startsWithIgnoreCase ("linear") ? juce::String ("linear") : juce::String (in ? "easeIn" : "easeOut");
                        };
                        if (c.fadeIn.length > 0)
                        {
                            auto* fi = p->createNewChildElement ("fadeIn");
                            fi->setAttribute ("type", typeFor (c.fadeIn.shape, true));
                            fi->setAttribute ("duration", rt (c.fadeIn.length, sr));
                            if (! lc.crossfadeIn) ++report.fades;
                        }
                        if (c.fadeOut.length > 0)
                        {
                            auto* fo = p->createNewChildElement ("fadeOut");
                            fo->setAttribute ("type", typeFor (c.fadeOut.shape, false));
                            fo->setAttribute ("duration", rt (c.fadeOut.length, sr));
                            if (! lc.crossfadeOut) ++report.fades;
                        }
                    }
                }
                if (lc.crossfadeIn) ++report.crossfades;
                ++report.clips;
                end = juce::jmax (end, lead + c.end());
            }
        }
    }
    // the gap and the sequence last a whole number of frames
    const auto frames = clock.frameOf (tcStart + juce::jmax ((juce::int64) 1, end) - 1) - f0 + 1;
    const auto dur = clock.frameStart (f0 + frames) - tcStart;
    gap->setAttribute ("duration", rt (dur, sr));
    seq->setAttribute ("duration", rt (dur, sr));
    for (auto& m : t.markers)
    {
        auto* mk = gap->createNewChildElement ("marker");
        mk->setAttribute ("start", rt (tcStart + lead + m.position, sr));
        mk->setAttribute ("duration", rt (juce::jmax ((juce::int64) clock.frameStart (1), m.length), sr));
        mk->setAttribute ("value", tl::plain (m.name));
        ++report.markers;
    }
    // FCP lists the gap's children by kind: markers before the clips
    for (auto* mk = gap->getChildByName ("marker"); mk != nullptr;)
    {
        auto* next = mk->getNextElementWithTagName ("marker");
        gap->removeChildElement (mk, false);
        gap->insertChildElement (mk, 0);
        mk = next;
    }
    report.ok = true;
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE fcpxml>\n" + root.toString (juce::XmlElement::TextFormat().withoutHeader());
}

//==============================================================================
namespace
{
    bool readXmeml (juce::XmlElement& root, int sr, tl::Timeline& out, tl::Report& report)
    {
        report.format = "Final Cut XML (FCP 7)";
        auto* seq = findFirst (root, "sequence");
        if (seq == nullptr) { report.error = "it has no sequence"; return false; }
        auto* rateEl = seq->getChildByName ("rate");
        const int timebase = (int) juce::jmax ((juce::int64) 1, intOf (rateEl, "timebase", 25));
        const bool ntsc = textOf (rateEl, "ntsc").equalsIgnoreCase ("TRUE");
        auto* tcEl = seq->getChildByName ("timecode");
        const bool drop = textOf (tcEl, "displayformat").equalsIgnoreCase ("DF");
        out.rateIndex = tc::closestRate (ntsc ? timebase * 1000.0 / 1001.0 : (double) timebase, drop);
        out.sampleRate = sr;
        out.title = textOf (seq, "name");
        const tl::Clock clock (sr, out.rate());
        juce::int64 f0 = intOf (tcEl, "frame", -1);
        if (f0 < 0)
            if (auto v = tc::parse (textOf (tcEl, "string"), out.rate())) f0 = *v;
        f0 = juce::jmax ((juce::int64) 0, f0);
        out.startSamples = clock.frameStart (f0);
        auto rel = [&] (juce::int64 frame) { return clock.frameStart (f0 + frame) - out.startSamples; };

        // file definitions anywhere in the sequence: id -> (path, name, channels)
        struct FileDef { juce::String path, name; int channels = 1; };
        std::map<juce::String, FileDef> files;
        std::function<void (juce::XmlElement&)> collect = [&] (juce::XmlElement& e)
        {
            if (e.hasTagName ("file") && e.getNumChildElements() > 0)
            {
                FileDef d;
                d.path = tl::pathFromUrl (textOf (&e, "pathurl"));
                d.name = textOf (&e, "name");
                if (auto* m = e.getChildByName ("media")) if (auto* a = m->getChildByName ("audio"))
                    d.channels = (int) juce::jmax ((juce::int64) 1, intOf (a, "channelcount", 1));
                files[e.getStringAttribute ("id")] = d;
            }
            for (auto* c : e.getChildIterator()) collect (*c);
        };
        collect (*seq);

        int video = 0;
        if (auto* m = seq->getChildByName ("media"))
        {
            if (auto* v = m->getChildByName ("video"))
                for (auto* t : v->getChildWithTagNameIterator ("track")) video += t->getNumChildElements();
            if (auto* a = m->getChildByName ("audio"))
            {
                int trackNo = 0;
                for (auto* trackEl : a->getChildWithTagNameIterator ("track"))
                {
                    ++trackNo;
                    struct Item { bool clip = false; juce::int64 start = 0, end = 0, in = 0, out = 0; juce::String alignment, shape; juce::XmlElement* e = nullptr; };
                    std::vector<Item> items;
                    for (auto* c : trackEl->getChildIterator())
                    {
                        Item it;
                        it.e = c;
                        it.start = intOf (c, "start", 0);
                        it.end = intOf (c, "end", 0);
                        if (c->hasTagName ("clipitem"))
                        {
                            it.clip = true;
                            it.in = intOf (c, "in", 0);
                            it.out = intOf (c, "out", 0);
                        }
                        else if (c->hasTagName ("transitionitem"))
                        {
                            it.alignment = textOf (c, "alignment").toLowerCase();
                            it.shape = shapeForEffect (textOf (c->getChildByName ("effect"), "effectid"));
                        }
                        else continue;
                        items.push_back (it);
                    }

                    tl::Track tr;
                    tr.name = trackEl->getStringAttribute ("MZ.TrackName", "Audio " + juce::String (trackNo));
                    const bool stereoTrack = trackEl->getStringAttribute ("premiereTrackType").equalsIgnoreCase ("Stereo");
                    auto editPoint = [] (const Item& t)
                    {
                        if (t.alignment.startsWith ("start")) return t.start;
                        if (t.alignment.startsWith ("end")) return t.end;
                        return t.start + (t.end - t.start) / 2;
                    };
                    for (size_t i = 0; i < items.size(); ++i)
                    {
                        const auto& it = items[i];
                        if (! it.clip) continue;
                        juce::int64 s = it.start, e = it.end, in = it.in;
                        tl::Clip c;
                        if (s < 0)
                        {
                            if (i == 0 || items[i - 1].clip) continue;
                            const auto& t = items[i - 1];
                            s = t.start;
                            in -= editPoint (t) - t.start;
                            c.fadeIn = { rel (t.end) - rel (t.start), t.shape };
                            if (i >= 2 && items[i - 2].clip) ++report.crossfades; else ++report.fades;
                        }
                        if (e < 0)
                        {
                            if (i + 1 >= items.size() || items[i + 1].clip) continue;
                            const auto& t = items[i + 1];
                            e = t.end;
                            c.fadeOut = { rel (t.end) - rel (t.start), t.shape };
                            if (! (i + 2 < items.size() && items[i + 2].clip)) ++report.fades;
                        }
                        if (e <= s) continue;
                        c.start = rel (s);
                        c.length = rel (e) - c.start;
                        c.offset = clock.frameStart (juce::jmax ((juce::int64) 0, in));
                        c.name = textOf (it.e, "name");
                        c.muted = textOf (it.e, "enabled").equalsIgnoreCase ("FALSE");
                        if (auto* fileEl = it.e->getChildByName ("file"))
                        {
                            const auto& d = files[fileEl->getStringAttribute ("id")];
                            if (d.path.startsWithChar ('/')) c.file = juce::File (d.path);
                            c.sourceName = d.name.isNotEmpty() ? d.name : d.path.fromLastOccurrenceOf ("/", false, false);
                            const int idx = (int) intOf (it.e->getChildByName ("sourcetrack"), "trackindex", 1);
                            if (d.channels > 1 && ! stereoTrack) c.channels = { juce::jlimit (0, d.channels - 1, idx - 1) };
                        }
                        for (auto* fx : it.e->getChildWithTagNameIterator ("filter"))
                            if (auto* ef = fx->getChildByName ("effect"); ef != nullptr && textOf (ef, "effectid").equalsIgnoreCase ("audiolevels"))
                                for (auto* p : ef->getChildWithTagNameIterator ("parameter"))
                                    if (textOf (p, "parameterid").equalsIgnoreCase ("level") && textOf (p, "value").isNotEmpty())
                                        c.gainDb = gainToDb (textOf (p, "value").getDoubleValue());
                        if (c.name.isEmpty()) c.name = c.sourceName.upToLastOccurrenceOf (".", false, false);
                        tr.clips.push_back (std::move (c));
                    }
                    if (! tr.clips.empty()) { report.clips += (int) tr.clips.size(); out.tracks.push_back (std::move (tr)); }
                }
            }
        }
        for (auto* mk : seq->getChildWithTagNameIterator ("marker"))
        {
            const auto in = intOf (mk, "in", 0), o = intOf (mk, "out", -1);
            out.markers.push_back ({ textOf (mk, "name"), rel (in), o > in ? rel (o) - rel (in) : 0 });
            ++report.markers;
        }
        if (video > 0) report.note (juce::String (video) + " video item" + (video == 1 ? " was" : "s were") + " left out");
        report.tracks = (int) out.tracks.size();
        if (out.tracks.empty()) { report.error = "it has no audio clips"; return false; }
        report.ok = true;
        return true;
    }

    //==============================================================================
    bool readFcpxml (juce::XmlElement& root, int sr, tl::Timeline& out, tl::Report& report)
    {
        report.format = "FCPXML";
        struct Asset { juce::String path, name; int channels = 1; juce::int64 start = 0; bool audio = true; };
        std::map<juce::String, Asset> assets;
        std::map<juce::String, juce::String> formats;      // id -> frameDuration
        if (auto* res = root.getChildByName ("resources"))
            for (auto* e : res->getChildIterator())
            {
                if (e->hasTagName ("format")) formats[e->getStringAttribute ("id")] = e->getStringAttribute ("frameDuration");
                if (! e->hasTagName ("asset")) continue;
                Asset a;
                a.name = e->getStringAttribute ("name");
                a.path = tl::pathFromUrl (e->getStringAttribute ("src"));
                if (auto* rep = e->getChildByName ("media-rep")) a.path = tl::pathFromUrl (rep->getStringAttribute ("src"));
                a.channels = juce::jmax (1, e->getIntAttribute ("audioChannels", 1));
                a.start = parseTime (e->getStringAttribute ("start", "0s"), sr);
                a.audio = e->getStringAttribute ("hasAudio", "1") != "0";
                assets[e->getStringAttribute ("id")] = a;
            }

        auto* seq = findFirst (root, "sequence");
        if (seq == nullptr) { report.error = "it has no sequence"; return false; }
        const auto fd = formats.count (seq->getStringAttribute ("format")) > 0 ? formats[seq->getStringAttribute ("format")] : juce::String ("1/25s");
        out.rateIndex = tc::closestRate (fpsOf (fd), seq->getStringAttribute ("tcFormat").equalsIgnoreCase ("DF"));
        out.sampleRate = sr;
        out.startSamples = parseTime (seq->getStringAttribute ("tcStart", "0s"), sr);
        if (auto* project = findFirst (root, "project")) out.title = project->getStringAttribute ("name");

        std::map<int, tl::Track> lanes;
        int skipped = 0;
        auto addClip = [&] (juce::XmlElement& e, int lane, juce::int64 timelinePos, const juce::String& ref, juce::int64 srcStart, juce::int64 duration)
        {
            if (assets.count (ref) == 0 || ! assets[ref].audio) { ++skipped; return; }
            const auto& a = assets[ref];
            tl::Clip c;
            c.start = timelinePos - out.startSamples;
            c.length = duration;
            c.offset = juce::jmax ((juce::int64) 0, srcStart - a.start);
            c.name = e.getStringAttribute ("name", a.name);
            if (a.path.startsWithChar ('/')) c.file = juce::File (a.path);
            c.sourceName = a.path.fromLastOccurrenceOf ("/", false, false);
            c.muted = e.getStringAttribute ("enabled", "1") == "0";
            if (auto* acs = e.getChildByName ("audio-channel-source"))
            {
                for (auto ch : juce::StringArray::fromTokens (acs->getStringAttribute ("srcCh"), ", ", ""))
                    if (ch.trim().isNotEmpty()) c.channels.push_back (juce::jlimit (0, a.channels - 1, ch.getIntValue() - 1));
                if ((int) c.channels.size() == a.channels) c.channels.clear();
            }
            if (auto* av = e.getChildByName ("adjust-volume"))
            {
                c.gainDb = av->getStringAttribute ("amount", "0dB").upToFirstOccurrenceOf ("dB", false, true).getDoubleValue();
                for (auto* p : av->getChildWithTagNameIterator ("param"))
                {
                    if (auto* fi = p->getChildByName ("fadeIn"))
                        c.fadeIn = { parseTime (fi->getStringAttribute ("duration"), sr), fi->getStringAttribute ("type") == "linear" ? "linear" : "equalPower" };
                    if (auto* fo = p->getChildByName ("fadeOut"))
                        c.fadeOut = { parseTime (fo->getStringAttribute ("duration"), sr), fo->getStringAttribute ("type") == "linear" ? "linear" : "equalPower" };
                }
            }
            auto& tr = lanes[lane];
            const auto note = textOf (&e, "note");
            if (tr.name.isEmpty())
                tr.name = note.startsWith ("Track: ") ? note.substring (7) : (lane == 0 ? juce::String ("Storyline") : "Lane " + juce::String (lane));
            tr.clips.push_back (std::move (c));
        };

        // an element's local time -> timeline time: parentPos + (t - parentStart)
        std::function<void (juce::XmlElement&, juce::int64, juce::int64, int)> walk = [&] (juce::XmlElement& parent, juce::int64 parentPos, juce::int64 parentStart, int parentLane)
        {
            for (auto* e : parent.getChildIterator())
            {
                if (e->hasTagName ("marker") || e->hasTagName ("chapter-marker"))
                {
                    const auto at = parentPos + parseTime (e->getStringAttribute ("start"), sr) - parentStart;
                    out.markers.push_back ({ e->getStringAttribute ("value"), at - out.startSamples, parseTime (e->getStringAttribute ("duration"), sr) });
                    ++report.markers;
                    continue;
                }
                const bool story = e->hasTagName ("asset-clip") || e->hasTagName ("clip") || e->hasTagName ("gap") || e->hasTagName ("audio")
                                   || e->hasTagName ("video") || e->hasTagName ("ref-clip") || e->hasTagName ("sync-clip") || e->hasTagName ("mc-clip")
                                   || e->hasTagName ("title");
                if (! story) continue;
                // a clip's own media (not connected to it): read with the clip
                if (parent.hasTagName ("clip") && (e->hasTagName ("audio") || e->hasTagName ("video")) && ! e->hasAttribute ("lane")) continue;
                const int lane = e->hasAttribute ("lane") ? e->getIntAttribute ("lane") : parentLane;
                const auto pos = parentPos + parseTime (e->getStringAttribute ("offset", "0s"), sr) - parentStart;
                const auto start = parseTime (e->getStringAttribute ("start", "0s"), sr);
                const auto duration = parseTime (e->getStringAttribute ("duration", "0s"), sr);
                if (e->hasTagName ("asset-clip") || e->hasTagName ("audio"))
                    addClip (*e, lane, pos, e->getStringAttribute ("ref"), start, duration);
                else if (e->hasTagName ("clip"))
                {
                    // a clip wraps its media: <clip offset start duration><audio ref offset start .../></clip>
                    if (auto* au = e->getChildByName ("audio"); au != nullptr && e->getChildByName ("video") == nullptr)
                    {
                        const auto aStart = parseTime (au->getStringAttribute ("start", "0s"), sr);
                        const auto aOffset = parseTime (au->getStringAttribute ("offset", "0s"), sr);
                        addClip (*e, lane, pos, au->getStringAttribute ("ref"), aStart + (start - aOffset), duration);
                    }
                    else if (e->getChildByName ("video") != nullptr) ++skipped;
                }
                else if (e->hasTagName ("ref-clip") || e->hasTagName ("sync-clip") || e->hasTagName ("mc-clip") || e->hasTagName ("title") || e->hasTagName ("video"))
                    ++skipped;
                // connected items (and those of a gap): in this element's local time
                walk (*e, pos, start, lane);
            }
        };
        if (auto* spine = seq->getChildByName ("spine")) walk (*spine, 0, 0, 0);

        for (auto& [lane, tr] : lanes)
        {
            std::stable_sort (tr.clips.begin(), tr.clips.end(), [] (const tl::Clip& a, const tl::Clip& b) { return a.start < b.start; });
            report.clips += (int) tr.clips.size();
            for (auto& c : tr.clips) { if (c.fadeIn.length > 0) ++report.fades; if (c.fadeOut.length > 0) ++report.fades; }
        }
        // tracks top to bottom: the storyline, then lanes -1, -2...; lanes above the storyline (1, 2...) after
        if (lanes.count (0) > 0) out.tracks.push_back (lanes[0]);
        for (auto it = lanes.rbegin(); it != lanes.rend(); ++it) if (it->first < 0) out.tracks.push_back (it->second);
        for (auto& [lane, tr] : lanes) if (lane > 0) out.tracks.push_back (tr);
        if (skipped > 0) report.note (juce::String (skipped) + " video, title, compound or multicam item" + (skipped == 1 ? " was" : "s were") + " left out");
        report.tracks = (int) out.tracks.size();
        if (out.tracks.empty()) { report.error = "it has no audio clips"; return false; }
        report.ok = true;
        return true;
    }
}

bool read (const juce::String& xml, int sampleRate, tl::Timeline& out, tl::Report& report)
{
    auto root = juce::XmlDocument::parse (xml);
    if (root == nullptr) { report.format = "Final Cut XML"; report.error = "it isn't readable XML"; return false; }
    if (root->hasTagName ("fcpxml")) return readFcpxml (*root, sampleRate, out, report);
    if (root->hasTagName ("xmeml")) return readXmeml (*root, sampleRate, out, report);
    report.format = "Final Cut XML";
    report.error = "it is neither FCP 7 XML (xmeml) nor FCPXML";
    return false;
}
}
