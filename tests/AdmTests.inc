// Included by EngineSelfTest.cpp. Tonkori Immersive, phase 7 (Build 55, lane C): ADM in BW64, self-test group 76.
// Written before the code it tests (docs/DESIGN-IMMERSIVE.md, section 4, phase 7).
//
// The BW64 container (BS.2088): written as BW64 with ds64, chna and axml, and read back bit for bit; EAR's own
// container test files (BW64, RF64, no ds64, 16-bit, 32-bit) read as EAR reads them. The ADM (BS.2076): 8 bed
// channels (a 7.1 bed through the BS.2094 common definitions) and 16 moving objects, polar and Cartesian, with
// extent, divergence, zone exclusion, channel lock, screen reference, gain, jumps and interpolation lengths,
// written and read back with every block the same and the positions equal at ten checked times within 1e-4.
// EAR as the oracle: EAR's reading of the file Tonkori writes, and the files EAR writes, stored in
// tests/immersive/adm/ by tools/ear-oracle/adm_vectors.py (the self-test never runs Python), must agree with
// Tonkori's reading within 1e-4.

#include "immersive/Adm.h"
#include "immersive/AdmSession.h"
#if __has_include("immersive/ObjectRenderer.h")      // phase 2's renderer (lane B): the render comparison runs once it is in the build
 #include "immersive/AdmRender.h"
 #define TONKORI_ADM_RENDER 1
#endif

namespace admtest
{
    namespace im = tonkori::immersive;
    namespace adm = tonkori::immersive::adm;
    namespace bw = tonkori::immersive::bw64;

    constexpr double rate = 48000.0;

    inline juce::File vectors() { return juce::File (TONKORI_SOURCE_DIR).getChildFile ("tests/immersive/adm"); }

    /** Audio that survives 24-bit exactly: whole steps of 2^-23. */
    inline juce::AudioBuffer<float> audio (int channels, int frames, int seed)
    {
        juce::AudioBuffer<float> b (channels, frames);
        juce::Random r (seed);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < frames; ++i)
                b.setSample (c, i, (float) (r.nextInt (2 * 2500000) - 2500000) / 8388608.0f);
        return b;
    }

    inline bool sameAudio (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, float tol = 0.0f)
    {
        if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples()) return false;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i)
                if (std::abs (a.getSample (c, i) - b.getSample (c, i)) > tol) return false;
        return true;
    }

    /** 8 bed channels (7.1) and 16 moving objects, one second, five blocks each. */
    inline adm::Document scene()
    {
        adm::Document d;
        d.programme = "Phase 7 Test Scene";
        d.sampleRate = rate;
        adm::Bed bed;
        bed.name = "Bed 7.1";
        bed.layout = im::preset ("7.1");
        for (int i = 0; i < 8; ++i) bed.tracks.push_back (i);
        d.beds.push_back (bed);
        for (int i = 0; i < 16; ++i)
        {
            adm::Object o;
            o.name = "Object " + juce::String (i + 1);
            o.track = 8 + i;
            for (int k = 0; k < 5; ++k)
            {
                adm::Block b;
                b.rtime = k * 0.2;
                b.duration = 0.2;
                const double a = juce::degreesToRadians (i * 22.5 + k * 30.0);
                auto& p = b.meta.position;
                p.cartesian = i % 2 == 0;
                if (p.cartesian) { p.x = 0.8 * std::cos (a); p.y = 0.8 * std::sin (a); p.z = 0.1 * k - 0.2; }
                else
                {
                    double az = i * 22.5 + k * 30.0;
                    while (az > 180.0) az -= 360.0;
                    p.azimuth = az; p.elevation = 10.0 * k - 20.0; p.distance = 0.9;
                }
                if (k > 0 && i % 4 == 1) { b.jump = true; b.interpolationLength = 0.05; }
                if (k > 0 && i % 4 == 3) { b.jump = true; b.interpolationLength = 0.0; }
                auto& m = b.meta;
                if (i == 0) { m.gain = 0.5; m.width = 0.2; m.height = 0.1; m.depth = 0.3; }
                if (i == 1) { m.width = 30; m.height = 10; m.divergence = 0.5; m.divergenceRange = 45; }
                if (i == 2) { m.zones.push_back ({ true, -1, -0.5, -1, 0, -1, 1 }); m.divergence = 0.25; m.divergenceRange = 0.3; }
                if (i == 3) m.zones.push_back ({ false, 100, 180, -10, 40, 0, 0 });
                if (i == 4) { m.channelLock = true; m.channelLockMaxDistance = 0.5; }
                if (i == 5) m.screenRef = true;
                o.blocks.push_back (b);
            }
            d.objects.push_back (o);
        }
        return d;
    }

    inline juce::String sameMeta (const im::ObjectMeta& a, const im::ObjectMeta& b, double tol)
    {
        auto near = [tol] (double x, double y) { return std::abs (x - y) <= tol; };
        const auto& p = a.position; const auto& q = b.position;
        if (p.cartesian != q.cartesian) return "cartesian flag";
        if (p.cartesian ? ! (near (p.x, q.x) && near (p.y, q.y) && near (p.z, q.z))
                        : ! (near (p.azimuth, q.azimuth) && near (p.elevation, q.elevation) && near (p.distance, q.distance))) return "position";
        if (! near (a.gain, b.gain)) return "gain";
        if (! near (a.width, b.width) || ! near (a.height, b.height) || ! near (a.depth, b.depth)) return "extent";
        if (! near (a.divergence, b.divergence) || (a.divergence != 0 && ! near (a.divergenceRange, b.divergenceRange))) return "divergence";
        if (a.channelLock != b.channelLock || (a.channelLock && ! near (a.channelLockMaxDistance, b.channelLockMaxDistance))) return "channel lock";
        if (a.screenRef != b.screenRef) return "screen reference";
        if (a.zones.size() != b.zones.size()) return "zone count";
        for (size_t z = 0; z < a.zones.size(); ++z)
        {
            auto& u = a.zones[z]; auto& v = b.zones[z];
            if (u.cartesian != v.cartesian || ! near (u.minX, v.minX) || ! near (u.maxX, v.maxX) || ! near (u.minY, v.minY) || ! near (u.maxY, v.maxY)
                || (u.cartesian && (! near (u.minZ, v.minZ) || ! near (u.maxZ, v.maxZ)))) return "zone " + juce::String ((int) z);
        }
        return {};
    }

    inline juce::String sameDocument (const adm::Document& a, const adm::Document& b, double tol)
    {
        if (a.beds.size() != b.beds.size()) return juce::String ((int) a.beds.size()) + " beds against " + juce::String ((int) b.beds.size());
        for (size_t i = 0; i < a.beds.size(); ++i)
        {
            if (a.beds[i].tracks != b.beds[i].tracks) return "bed " + juce::String ((int) i) + " tracks";
            if (a.beds[i].layout.channels() != b.beds[i].layout.channels()) return "bed " + juce::String ((int) i) + " channels";
            for (size_t s = 0; s < a.beds[i].layout.speakers.size(); ++s)
                if (a.beds[i].layout.speakers[s].label != b.beds[i].layout.speakers[s].label) return "bed speaker " + juce::String ((int) s) + " label";
        }
        if (a.objects.size() != b.objects.size()) return juce::String ((int) a.objects.size()) + " objects against " + juce::String ((int) b.objects.size());
        for (size_t i = 0; i < a.objects.size(); ++i)
        {
            auto& o = a.objects[i]; auto& r = b.objects[i];
            const auto tag = "object " + juce::String ((int) i + 1) + ": ";
            if (o.name != r.name) return tag + "name '" + r.name + "'";
            if (o.track != r.track) return tag + "track " + juce::String (r.track);
            if (o.blocks.size() != r.blocks.size()) return tag + juce::String ((int) r.blocks.size()) + " blocks";
            for (size_t k = 0; k < o.blocks.size(); ++k)
            {
                auto& x = o.blocks[k]; auto& y = r.blocks[k];
                if (std::abs (x.rtime - y.rtime) > 1e-9 || std::abs (x.duration - y.duration) > 1e-9) return tag + "block " + juce::String ((int) k) + " timing";
                if (x.jump != y.jump || (x.jump && std::abs (x.interpolationLength - y.interpolationLength) > 1e-9)) return tag + "block " + juce::String ((int) k) + " jump";
                const auto m = sameMeta (x.meta, y.meta, tol);
                if (m.isNotEmpty()) return tag + "block " + juce::String ((int) k) + " " + m;
            }
        }
        return {};
    }

    //==============================================================================
    // EAR's reading, as tools/ear-oracle/adm_vectors.py stores it

    inline juce::String stripUrn (const juce::String& label) { return label.fromLastOccurrenceOf (":", false, false).trim(); }

    inline juce::String bedLabel (const juce::String& label)
    {
        const auto l = stripUrn (label);
        if (l == "LFE" || l == "LFEL") return "LFE1";
        if (l == "LFER") return "LFE2";
        return l;
    }

    inline juce::String agreesWithEar (const juce::var& ear, const adm::Document& d, const bw::Info& info, double tol)
    {
        if (! ear.isObject()) return "no EAR vector (run tools/ear-oracle/adm_vectors.py)";
        if ((int) ear["channels"] != info.channels || (int) ear["rate"] != (int) info.rate || (juce::int64) ear["frames"] != info.frames)
            return "EAR reads " + ear["channels"].toString() + " channels, " + ear["frames"].toString() + " frames";
        size_t nObject = 0, nBed = 0;
        auto* items = ear["items"].getArray();
        if (items == nullptr) return "EAR vector has no items";
        for (auto& item : *items)
        {
            const auto type = item["type"].toString();
            auto* chans = item["channels"].getArray();
            if (chans == nullptr) return "EAR item without channels";
            if (type == "Objects")
            {
                for (auto& ch : *chans)
                {
                    if (nObject >= d.objects.size()) return "EAR finds more objects than Tonkori (" + juce::String ((int) d.objects.size()) + ")";
                    auto& o = d.objects[nObject++];
                    auto* blocks = ch["blocks"].getArray();
                    if (blocks == nullptr || (size_t) blocks->size() != o.blocks.size())
                        return o.name + ": EAR finds " + juce::String (blocks != nullptr ? blocks->size() : 0) + " blocks, Tonkori " + juce::String ((int) o.blocks.size());
                    auto* tracks = item["tracks"].getArray();
                    if (tracks == nullptr || tracks->isEmpty() || (int) (*tracks)[0] != o.track) return o.name + ": track differs";
                    for (int k = 0; k < blocks->size(); ++k)
                    {
                        const auto e = (*blocks)[k];
                        auto& b = o.blocks[(size_t) k];
                        if (std::abs ((double) e["rtime"] - b.rtime) > 1e-9) return o.name + " block " + juce::String (k) + ": rtime";
                        if (! e["duration"].isVoid() && std::abs ((double) e["duration"] - b.duration) > 1e-9) return o.name + " block " + juce::String (k) + ": duration";
                        if ((bool) e["jump"] != b.jump || (b.jump && std::abs ((double) e["interpolationLength"] - b.interpolationLength) > 1e-9))
                            return o.name + " block " + juce::String (k) + ": jumpPosition";
                        im::ObjectMeta m;
                        m.position.cartesian = (bool) e["cartesian"];
                        if (m.position.cartesian) { m.position.x = e["x"]; m.position.y = e["y"]; m.position.z = e["z"]; }
                        else { m.position.azimuth = e["azimuth"]; m.position.elevation = e["elevation"]; m.position.distance = e["distance"]; }
                        m.gain = e["gain"]; m.width = e["width"]; m.height = e["height"]; m.depth = e["depth"];
                        m.divergence = e["divergence"];
                        m.divergenceRange = e["divergenceRange"].isVoid() ? b.meta.divergenceRange : (double) e["divergenceRange"];
                        m.channelLock = e["channelLock"];
                        m.channelLockMaxDistance = e["maxDistance"].isVoid() ? b.meta.channelLockMaxDistance : (double) e["maxDistance"];
                        m.screenRef = e["screenRef"];
                        if (auto* zs = e["zones"].getArray())
                            for (auto& z : *zs)
                                m.zones.push_back ({ (bool) z["cartesian"], z["minX"], z["maxX"], z["minY"], z["maxY"], z["minZ"], z["maxZ"] });
                        const auto diff = sameMeta (m, b.meta, tol);
                        if (diff.isNotEmpty()) return o.name + " block " + juce::String (k) + ": " + diff + " (EAR against Tonkori)";
                    }
                }
            }
            else if (type == "DirectSpeakers")
            {
                if (nBed >= d.beds.size()) return "EAR finds more DirectSpeakers items than Tonkori's beds";
                auto& bed = d.beds[nBed++];
                if ((int) chans->size() != bed.layout.channels()) return bed.name + ": EAR finds " + juce::String (chans->size()) + " channels";
                auto* tracks = item["tracks"].getArray();
                for (int c = 0; c < chans->size(); ++c)
                {
                    const auto blk = (*chans)[c]["blocks"][0];
                    auto& sp = bed.layout.speakers[(size_t) c];
                    if (bedLabel (blk["label"].toString()) != sp.label) return bed.name + " channel " + juce::String (c) + ": label " + blk["label"].toString() + " against " + sp.label;
                    if (! (bool) item["common"]
                        && (std::abs ((double) blk["azimuth"] - sp.azimuth) > tol || std::abs ((double) blk["elevation"] - sp.elevation) > tol))
                        return bed.name + " channel " + juce::String (c) + ": position";
                    if (tracks == nullptr || c >= tracks->size() || (int) (*tracks)[c] != bed.tracks[(size_t) c]) return bed.name + " channel " + juce::String (c) + ": track";
                }
            }
        }
        if (nObject != d.objects.size()) return "Tonkori finds " + juce::String ((int) d.objects.size()) + " objects, EAR " + juce::String ((int) nObject);
        if (nBed != d.beds.size()) return "Tonkori finds " + juce::String ((int) d.beds.size()) + " beds, EAR " + juce::String ((int) nBed);
        return {};
    }

    inline juce::var earVector (const juce::String& name) { return juce::JSON::parse (vectors().getChildFile (name + ".json")); }

    //==============================================================================
    inline void containerTests (const juce::File& dir)
    {
        // write, read back
        {
            const auto f = dir.getChildFile ("container.wav");
            const auto in = audio (3, 4800, 1);
            const juce::String axml = "<ebuCoreMain><coreMetadata><format><audioFormatExtended/></format></coreMetadata></ebuCoreMain>";
            std::vector<bw::ChnaEntry> chna = { { 1, "ATU_00000001", "AT_00031001_01", "AP_00031001" }, { 2, "ATU_00000002", "AT_00031002_01", "AP_00031002" },
                                                { 3, "ATU_00000003", "AT_00031003_01", "AP_00031003" } };
            juce::String err;
            const bool w = bw::write (f, in, rate, 24, false, axml, chna, err);
            bw::Info info;
            juce::AudioBuffer<float> back;
            const bool r = w && bw::read (f, info, &back, err);
            const bool chnaSame = info.chna.size() == 3 && info.chna[2].uid == "ATU_00000003" && info.chna[1].trackRef == "AT_00031002_01" && info.chna[0].packRef == "AP_00031001"
                                  && info.chna[2].track == 3;
            check (w && r && info.form == "BW64" && info.ds64 && info.channels == 3 && info.bits == 24 && info.frames == 4800 && info.axml == axml && chnaSame
                   && sameAudio (in, back),
                   "BW64 (BS.2088) written and read back: the BW64 form with its ds64 sizes, fmt, chna (3 track UIDs) and axml as written, 24-bit audio bit for bit"
                   + (err.isEmpty() ? juce::String() : " (" + err + ")"));

            const auto f2 = dir.getChildFile ("container float.wav");
            const auto in2 = audio (2, 1000, 2);
            bw::Info i2;
            juce::AudioBuffer<float> back2;
            const bool ok2 = bw::write (f2, in2, 96000.0, 32, true, {}, {}, err) && bw::read (f2, i2, &back2, err);
            const auto f3 = dir.getChildFile ("container 16.wav");
            auto in3 = audio (1, 1000, 3);
            for (int i = 0; i < in3.getNumSamples(); ++i) in3.setSample (0, i, std::round (in3.getSample (0, i) * 32768.0f) / 32768.0f);
            bw::Info i3;
            juce::AudioBuffer<float> back3;
            const bool ok3 = bw::write (f3, in3, rate, 16, false, {}, {}, err) && bw::read (f3, i3, &back3, err);
            check (ok2 && i2.isFloat && i2.bits == 32 && (int) i2.rate == 96000 && sameAudio (in2, back2) && ok3 && i3.bits == 16 && sameAudio (in3, back3) && i3.chna.empty(),
                   "BW64 with 32-bit float and 16-bit audio, and with no ADM chunks, read back bit for bit");
        }

        // EAR's own container test files, as EAR reads them
        {
            juce::StringArray bad;
            int n = 0;
            for (auto name : { "rect_24bit", "rect_24bit_rf64", "rect_24bit_nods64", "rect_16bit", "rect_32bit" })
            {
                const auto f = vectors().getChildFile (juce::String ("ear-") + name + ".wav");
                const auto ear = earVector (juce::String ("ear-") + name);
                bw::Info info;
                juce::AudioBuffer<float> b;
                juce::String err;
                const bool read = bw::read (f, info, &b, err);
                if (ear.isObject() && ear.hasProperty ("refused"))           // EAR refuses it as malformed: so must Tonkori
                {
                    if (! read && err.isNotEmpty()) ++n; else bad.add (juce::String (name) + ": read, but EAR refuses it (" + ear["refused"].toString() + ")");
                    continue;
                }
                if (! read) { bad.add (juce::String (name) + ": " + err); continue; }
                bool ok = ear.isObject() && (int) ear["channels"] == info.channels && (int) ear["rate"] == (int) info.rate && (int) ear["bits"] == info.bits
                          && (juce::int64) ear["frames"] == info.frames && (juce::String) ear["form"] == info.form;
                // EAR scales integer samples by 2^(n-1) - 1; Tonkori, as JUCE and most DAWs, by 2^(n-1): the same integers either way
                const double toTonkori = info.isFloat ? 1.0 : ((double) (1LL << (info.bits - 1)) - 1.0) / (double) (1LL << (info.bits - 1));
                if (ok)
                    for (int c = 0; c < info.channels; ++c)
                    {
                        double sum = 0;
                        for (int i = 0; i < b.getNumSamples(); ++i) sum += b.getSample (c, i);
                        ok = ok && std::abs (sum - (double) ear["sums"][c] * toTonkori) < 1e-7 * (double) info.frames;
                        for (int i = 0; ok && i < 8; ++i) ok = std::abs ((double) b.getSample (c, i) - (double) ear["first"][c][i] * toTonkori) < 1e-7;
                    }
                if (ok) ++n; else bad.add (name);
            }
            check (n == 5, "EAR's BW64 test files read as EAR reads them: BW64 with ds64, RF64, 16-bit and 32-bit by form, channels, rate, bits, frames "
                           "and samples (sums and first samples), and a BW64 without its ds64 refused as EAR refuses it - " + juce::String (n) + " of 5" + (bad.isEmpty() ? juce::String() : " (" + bad.joinIntoString (", ") + ")"));
        }
    }

    inline void sceneTests (const juce::File& dir)
    {
        const auto source = scene();
        const auto sound = audio (source.numTracks(), (int) rate, 7);
        const auto f = dir.getChildFile ("phase7 scene.wav");          // tools/ear-oracle/adm_vectors.py reads this file
        adm::Report wr, rr;
        const bool w = adm::writeFile (source, sound, 24, f, wr);
        adm::Document back;
        juce::AudioBuffer<float> heard;
        const bool r = w && adm::readFile (f, back, &heard, rr);
        const auto diff = r ? sameDocument (source, back, 1e-9) : rr.error;
        check (w && r && diff.isEmpty() && sameAudio (sound, heard) && back.programme == source.programme && back.sampleRate == rate,
               "ADM in BW64 written and read back: a 7.1 bed (8 channels, BS.2094 common definitions) and 16 moving objects (8 Cartesian, 8 polar; "
               "extent, divergence, zone exclusion, channel lock, screen reference, gain; jumps with and without an interpolation length), every block's "
               "times and metadata the same, 24 tracks of audio bit for bit" + (diff.isEmpty() ? juce::String() : " (" + diff + ")") + " [" + rr.summary() + "]");

        // positions at ten times
        int checked = 0;
        double worst = 0;
        for (int i = 0; r && i < 16 && i < (int) back.objects.size(); ++i)
            for (int t = 0; t < 10; ++t)
            {
                const double at = 0.03 + t * 0.097;
                const auto a = adm::positionAt (source.objects[(size_t) i], at), b = adm::positionAt (back.objects[(size_t) i], at);
                const double d = a.cartesian ? std::max ({ std::abs (a.x - b.x), std::abs (a.y - b.y), std::abs (a.z - b.z) })
                                             : std::max ({ std::abs (a.azimuth - b.azimuth), std::abs (a.elevation - b.elevation), std::abs (a.distance - b.distance) });
                worst = std::max (worst, d);
                ++checked;
            }
        check (checked == 160 && worst <= 1e-4, "16 moving objects' positions equal at ten checked times each after the round trip (worst "
                                                 + juce::String (worst, 12) + ", within 1e-4)");

        // the interpolation the positions follow
        {
            const auto& o = source.objects[0];                         // linear over each whole block
            const auto mid = adm::positionAt (o, 0.3);
            const auto& p = o.blocks[0].meta.position; const auto& q = o.blocks[1].meta.position;      // block 1 moves from block 0's position to its own
            const bool linear = std::abs (mid.x - (p.x + q.x) / 2) < 1e-12 && std::abs (mid.y - (p.y + q.y) / 2) < 1e-12;
            const auto& j = source.objects[1];                         // a jump with 0.05 s of interpolation
            const auto j1 = adm::positionAt (j, 0.425), j2 = adm::positionAt (j, 0.5);
            const auto& jp = j.blocks[1].meta.position; const auto& jq = j.blocks[2].meta.position;
            const bool jumped = std::abs (j1.azimuth - (jp.azimuth + jq.azimuth) / 2) < 1e-9 && std::abs (j2.azimuth - jq.azimuth) < 1e-12;
            const auto& s = source.objects[3];                         // a jump with none: a step
            const bool stepped = std::abs (adm::positionAt (s, 0.4).azimuth - s.blocks[2].meta.position.azimuth) < 1e-12
                                 && std::abs (adm::positionAt (s, 0.39999).azimuth - s.blocks[1].meta.position.azimuth) < 1e-12;
            check (linear && jumped && stepped, "Positions between blocks follow the ADM: across a whole block without jumpPosition, across the interpolation "
                                                "length with it, and a step when that length is 0");
        }

        // the time form: BS.2076-1's five decimals when every time fits them, else BS.2076-2's sample-exact times
        {
            bw::Info info;
            juce::String err;
            bw::read (f, info, nullptr, err);
            auto third = scene();
            third.objects[0].blocks[1].rtime = 1.0 / 3.0;
            third.objects[0].blocks[0].duration = 1.0 / 3.0;
            third.objects[0].blocks[1].duration = 0.4 - 1.0 / 3.0;
            const auto g = dir.getChildFile ("third.wav");
            adm::Report w3, r3;
            adm::Document back3;
            const bool ok = adm::writeFile (third, sound, 24, g, w3) && adm::readFile (g, back3, nullptr, r3);
            bw::Info info3;
            bw::read (g, info3, nullptr, err);
            const auto diff3 = ok ? sameDocument (third, back3, 1e-9) : r3.error;
            check (info.axml.contains ("version=\"ITU-R_BS.2076-1\"") && info.axml.contains ("rtime=\"00:00:00.20000\"")
                   && info3.axml.contains ("version=\"ITU-R_BS.2076-2\"") && info3.axml.contains ("rtime=\"00:00:00.16000S48000\"") && diff3.isEmpty(),
                   "Times are written as BS.2076-1's hh:mm:ss.zzzzz when every time fits five decimals, and as BS.2076-2's sample-exact form "
                   "(a block at 1/3 s: 00:00:00.16000S48000) when one does not, and read back exact either way" + (diff3.isEmpty() ? juce::String() : " (" + diff3 + ")"));
        }

        // EAR reads the file Tonkori wrote
        {
            bw::Info info;
            juce::String err;
            bw::read (f, info, nullptr, err);
            const auto diff2 = agreesWithEar (earVector ("ear-reads-tonkori"), source, info, 1e-9);
            check (diff2.isEmpty(), "EAR (BS.2127's reference) reads the file Tonkori wrote as Tonkori meant it: the 7.1 bed's eight common-definition channels "
                                    "and all 16 objects' 80 blocks, times exact, metadata within 1e-9" + (diff2.isEmpty() ? juce::String() : " (" + diff2 + ")"));
        }
    }

    inline void earFileTests()
    {
        for (auto name : { "ear-written", "ear-test_bwf" })
        {
            const auto f = vectors().getChildFile (juce::String (name) + ".wav");
            adm::Document d;
            adm::Report r;
            juce::AudioBuffer<float> b;
            const bool ok = adm::readFile (f, d, &b, r);
            bw::Info info;
            juce::String err;
            bw::read (f, info, nullptr, err);
            const auto diff = ok ? agreesWithEar (earVector (name), d, info, 1e-4) : r.error;
            check (ok && diff.isEmpty() && b.getNumChannels() == d.numTracks(),
                   juce::String (name) == "ear-written"
                       ? "A file EAR writes (EAR's ADM builder and BW64 writer: a 5.1 bed by common definitions, polar and Cartesian objects with jumps, "
                         "extent, divergence, zone exclusion, channel lock, screen reference and gain) reads in Tonkori as in EAR, within 1e-4"
                       : "EAR's ADM test file (two polar objects, one with a jump; three DirectSpeakers channels of their own, two sharing a track) "
                         "reads in Tonkori as in EAR, within 1e-4" + (diff.isEmpty() ? juce::String() : juce::String (" (") + diff + ")") + " [" + r.summary() + "]");
        }
    }

    inline void refusalTests (const juce::File& dir)
    {
        juce::String err;
        const auto plain = dir.getChildFile ("plain.wav");
        bw::write (plain, audio (2, 100, 4), rate, 24, false, {}, {}, err);
        const auto noChna = dir.getChildFile ("no chna.wav");
        bw::write (noChna, audio (1, 100, 5), rate, 24, false, "<ebuCoreMain/>", {}, err);
        const auto badXml = dir.getChildFile ("bad xml.wav");
        bw::write (badXml, audio (1, 100, 6), rate, 24, false, "<ebuCoreMain><coreMetadata>", { { 1, "ATU_00000001", "AT_00031001_01", "AP_00031001" } }, err);
        const auto junk = dir.getChildFile ("junk.wav");
        junk.replaceWithText ("RIFF not really");
        adm::Document d;
        adm::Report r1, r2, r3, r4;
        const bool a = adm::readFile (plain, d, nullptr, r1), b = adm::readFile (noChna, d, nullptr, r2), c = adm::readFile (badXml, d, nullptr, r3),
                   e = adm::readFile (junk, d, nullptr, r4);
        check (! a && ! b && ! c && ! e && r1.error.isNotEmpty() && r2.error.isNotEmpty() && r3.error.isNotEmpty() && r4.error.isNotEmpty(),
               "Files that are not ADM BW64 are refused with a message: a WAV with no ADM ('" + r1.error + "'), axml without chna ('" + r2.error
               + "'), broken ADM XML ('" + r3.error + "'), a damaged file ('" + r4.error + "')");
    }

    /** Tonkori's render of an ADM file against EAR's of the same file, stored by tools/ear-oracle/adm_vectors.py (both at
        -12 dB): docs/DESIGN-IMMERSIVE.md's -80 dB RMS. Beds are rendered where the layout has their speakers; EAR's own
        test file (DirectSpeakers channels the layout lacks, one with bounds) goes through phase 3's direct-speakers rules
        (main line, Build 55). */
    inline void renderTests (const juce::File& dir)
    {
       #if TONKORI_ADM_RENDER
        struct Case { juce::File file; const char* ear; const char* layout; const char* what; };
        const Case cases[] = { { dir.getChildFile ("phase7 scene.wav"), "ear-render-tonkori-4+7+0.wav", "7.1.4",
                                 "the file Tonkori wrote (the 7.1 bed and 16 moving objects) to 7.1.4" },
                               { vectors().getChildFile ("ear-written.wav"), "ear-render-written-4+5+0.wav", "5.1.4",
                                 "the file EAR wrote (a 5.1 bed, a polar and a Cartesian object with jumps, extent, divergence, zones, channel lock) to 5.1.4" },
                               { vectors().getChildFile ("ear-test_bwf.wav"), "ear-render-test_bwf-4+7+0.wav", "7.1.4",
                                 "EAR's own test file (two objects, one with a jump; DirectSpeakers U-030, M+045 bounded to 30..50 degrees and LFE1) to 7.1.4" } };
        for (auto& c : cases)
        {
            adm::Document d;
            adm::Report r;
            juce::AudioBuffer<float> tracks, ear;
            bw::Info info;
            juce::String err;
            const bool ok = adm::readFile (c.file, d, &tracks, r) && bw::read (vectors().getChildFile (c.ear), info, &ear, err);
            juce::StringArray remarks;
            const auto mine = ok ? adm::render (d, tracks, im::preset (c.layout), -12.0, remarks) : juce::AudioBuffer<float>();
            double e = 0, ref = 0;
            const bool shape = ok && mine.getNumChannels() == ear.getNumChannels() && mine.getNumSamples() == ear.getNumSamples();
            for (int ch = 0; shape && ch < ear.getNumChannels(); ++ch)
                for (int i = 0; i < ear.getNumSamples(); ++i)
                {
                    const double x = ear.getSample (ch, i), y = mine.getSample (ch, i);
                    e += (x - y) * (x - y); ref += x * x;
                }
            const double db = shape && ref > 0 ? 10.0 * std::log10 (std::max (e, 1e-30) / ref) : 0.0;
            check (shape && remarks.isEmpty() && db <= -80.0,
                   juce::String ("Tonkori renders ") + c.what + " within -80 dB RMS of EAR's render: " + juce::String (db, 1) + " dB"
                   + (remarks.isEmpty() ? juce::String() : " (" + remarks.joinIntoString ("; ") + ")") + (ok ? juce::String() : " (" + r.error + err + ")"));
        }
       #else
        juce::ignoreUnused (dir);
        std::cout << "        the render comparison with EAR runs once phase 2's renderer (immersive/ObjectRenderer.h) is in this build" << std::endl;
       #endif
    }

    inline juce::File wav (const juce::File& f, const juce::AudioBuffer<float>& b)
    {
        writeWav (f, b, rate, 24);
        return f;
    }

    /** A session's scene out to ADM and into a new session: a 5.1 bed track and two object tracks (one moving, with a
        clip offset, clip gain and a fade), their audio as the clips place it, metadata and movement unchanged. */
    inline void sessionTests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = aaftest::freshEdit (engine, dir.getChildFile ("adm source.tracktionedit"));
        auto* um = &edit->getUndoManager();
        edit->ensureNumberOfAudioTracks (3);
        auto tr = te::getAudioTracks (*edit);
        tr[0]->setName ("Bed 5.1"); tr[1]->setName ("Flyer"); tr[2]->setName ("Static");
        const auto bedAudio = audio (6, (int) rate, 11), flyAudio = audio (1, (int) rate, 12), staticAudio = audio (1, (int) rate, 13);
        auto sec = [] (double s) { return te::TimePosition::fromSeconds (s); };
        tr[0]->insertWaveClip ("bed", wav (dir.getChildFile ("bed 5.1.wav"), bedAudio), { { sec (0), sec (1) }, te::TimeDuration() }, false);
        auto fly = tr[1]->insertWaveClip ("fly", wav (dir.getChildFile ("fly.wav"), flyAudio), { { sec (0.25), sec (1) }, te::TimeDuration::fromSeconds (0.1) }, false);
        fly->setGainDB (-6.0f);
        tonkori::fades::setLength (*fly, true, te::TimeDuration::fromSeconds (0.05));
        tr[2]->insertWaveClip ("static", wav (dir.getChildFile ("static.wav"), staticAudio), { { sec (0), sec (1) }, te::TimeDuration() }, false);
        im::scene::addBed (*edit, tr[0]->itemID, "5.1", um);
        auto source = scene();
        auto flyNode = im::scene::addObject (*edit, tr[1]->itemID, source.objects[1].blocks[0].meta, um);
        juce::ValueTree motion (adm::motionType);
        for (auto& b : source.objects[1].blocks)
        {
            juce::ValueTree mb (adm::motionBlockType);
            mb.setProperty ("rtime", b.rtime, nullptr); mb.setProperty ("duration", b.duration, nullptr);
            mb.setProperty ("jump", b.jump, nullptr); mb.setProperty ("interpolationLength", b.interpolationLength, nullptr);
            im::scene::writeMeta (mb, b.meta, nullptr);
            motion.appendChild (mb, nullptr);
        }
        flyNode.appendChild (motion, um);
        im::scene::addObject (*edit, tr[2]->itemID, source.objects[0].blocks[0].meta, um);

        adm::Document out;
        juce::AudioBuffer<float> outAudio;
        adm::Report sr, wr, rr, pr;
        const bool snap = adm::fromScene (*edit, rate, out, outAudio, sr);
        // what the clips play: the flyer from 0.25 s, its source from 0.1 s, at -6 dB, faded in over 0.05 s
        bool placedRight = snap && outAudio.getNumChannels() == 8 && outAudio.getNumSamples() == (int) rate;
        if (placedRight)
        {
            const double g = juce::Decibels::decibelsToGain (-6.0);
            const int at = (int) (0.25 * rate), from = (int) (0.1 * rate), past = at + (int) (0.05 * rate) + 10;
            placedRight = outAudio.getSample (6, at - 1) == 0.0f && std::abs (outAudio.getSample (6, at)) < 1e-6
                          && std::abs (outAudio.getSample (6, past) - (float) (flyAudio.getSample (0, from + past - at) * g)) < 1e-6
                          && outAudio.getSample (0, 1234) == bedAudio.getSample (0, 1234) && outAudio.getSample (5, 999) == bedAudio.getSample (5, 999)
                          && outAudio.getSample (7, 4321) == staticAudio.getSample (0, 4321);
        }
        const auto f = dir.getChildFile ("session.wav");
        adm::Document back;
        juce::AudioBuffer<float> backAudio;
        const bool io = snap && adm::writeFile (out, outAudio, 24, f, wr) && adm::readFile (f, back, &backAudio, rr);
        auto fresh = aaftest::freshEdit (engine, dir.getChildFile ("adm back.tracktionedit"));
        fresh->getUndoManager().beginNewTransaction ("Import ADM BW64");
        const int made = io ? adm::toScene (*fresh, back, backAudio, dir.getChildFile ("Audio Files"), "session", te::TimePosition(), pr) : 0;
        adm::Document again;
        juce::AudioBuffer<float> againAudio;
        adm::Report ar;
        const bool snap2 = made > 0 && adm::fromScene (*fresh, rate, again, againAudio, ar);
        const auto diff = snap2 ? sameDocument (out, again, 1e-12) : ar.error + pr.error;
        const bool sameSound = snap2 && sameAudio (backAudio, againAudio) && sameAudio (outAudio, againAudio, 1.0f / 8388608.0f);
        const bool sceneBack = im::scene::beds (*fresh).size() == 1 && (juce::String) im::scene::beds (*fresh)[0][im::layoutProp] == "5.1"
                               && im::scene::objects (*fresh).size() == 2;
        check (snap && placedRight && io && made == 3 && diff.isEmpty() && sameSound && sceneBack,
               "A session's scene to ADM BW64 and into a new session: a 5.1 bed track and two object tracks, the audio as the clips place it (offset, "
               "-6 dB clip gain, a fade in), the moving object's 5 blocks and both objects' metadata back unchanged, the audio to the 24-bit step"
               + (diff.isEmpty() ? juce::String() : " (" + diff + ")") + (placedRight ? "" : " (clip audio misplaced)") + (sameSound ? "" : " (audio differs)")
               + " [" + rr.summary() + "]");
        fresh->getUndoManager().undo();
        check (te::getAudioTracks (*fresh).isEmpty() && im::scene::objects (*fresh).isEmpty() && im::scene::beds (*fresh).isEmpty(),
               "One undo takes an ADM import away: its tracks, its bed and its objects");
        adm::Document none;
        juce::AudioBuffer<float> noAudio;
        adm::Report nr;
        const bool refused = ! adm::fromScene (*fresh, rate, none, noAudio, nr);
        check (refused && nr.error.isNotEmpty(), "A session with no beds or objects writes no ADM and says why ('" + nr.error + "')");
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto d = dir.getChildFile ("adm");
        d.deleteRecursively();
        d.createDirectory();
        containerTests (d);
        sceneTests (d);
        earFileTests();
        refusalTests (d);
        renderTests (d);
        sessionTests (engine, d);
    }
}
