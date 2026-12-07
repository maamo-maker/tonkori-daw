#include "AafExport.h"
#include "AafWriter.h"
#include "../model/ClipFades.h"
#include "../model/FadeSpec.h"
#include "../model/GainLine.h"
#include "../model/Timecode.h"
#include "../engine/Resample.h"
#include <set>

namespace tonkori::exchange
{
using namespace tonkori::aafw;

namespace
{
    namespace id
    {
        const char* const soundData       = "01030202-0200-0000-060e-2b3404010101";
        const char* const timecodeData    = "01030201-0100-0000-060e-2b3404010101";
        const char* const markerData      = "01030201-1000-0000-060e-2b3404010101";   // DescriptiveMetadata
        const char* const gainOp          = "9d2ea894-0968-11d3-8a38-0050040ef7d2";
        const char* const panOp           = "9d2ea893-0968-11d3-8a38-0050040ef7d2";
        const char* const dissolveOp      = "0c3bea41-fc05-11d2-8a29-0050040ef7d2";
        const char* const levelParam      = "e4962320-2267-11d3-8a4c-0050040ef7d2";
        const char* const amplitudeParam  = "e4962321-2267-11d3-8a4c-0050040ef7d2";
        const char* const panParam        = "e4962322-2267-11d3-8a4c-0050040ef7d2";
        const char* const linear          = "5b6c85a4-0ede-11d3-80a9-006008143e6f";
        const char* const bspline         = "5b6c85a6-0ede-11d3-80a9-006008143e6f";
        const char* const logarithmic     = "15829ec3-1f24-458a-960d-c65bb23c2aa1";
        const char* const power           = "c09153f7-bd18-4e5a-ad09-cbdd654fa001";
        const char* const aafContainer    = "4313b571-d8ba-11d2-809b-006008143e6f";
        const char* const rationalType    = "03010100-0000-0000-060e-2b3401040101";
        const char* const int32Type       = "01010700-0000-0000-060e-2b3401040101";
        const char* const uint16Type      = "01010200-0000-0000-060e-2b3401040101";
        const char* const topLevel        = "0d010102-0101-0700-060e-2b3404010101";
        const char* const editProtocol    = "0d011201-0100-0000-060e-2b3404010105";
        const char* const product         = "6b3f7c2a-91d4-4e0b-a5c8-2f1e0d9b7a63";   // Tonkori DAW

        // Avid's extensions, as Media Composer writes them (Pro Tools, Resolve and LibAAF read them)
        const char* const taggedValueVector        = "05060800-0000-0000-060e-2b3401040101";
        const char* const componentAttributeList   = "60958184-47b1-11d4-a01c-0004ac969f50";
        const char* const timelineMobAttributeList = "107f8331-1914-4234-b2c4-5a3eb755b7ca";
        const char* const commentMarkerColor       = "e96e6d44-c383-11d3-a069-006094eb75cb";
        const char* const rgbColor                 = "e96e6d43-c383-11d3-a069-006094eb75cb";
    }

    juce::MemoryBlock key (const char* auid) { return enc::auid (Auid::parse (auid)); }

    juce::MemoryBlock rationalOf (double v)
    {
        const auto n = (juce::int64) std::llround (v * 1000000.0);
        return enc::rational ((int) juce::jlimit ((juce::int64) INT_MIN, (juce::int64) INT_MAX, n), 1000000);
    }

    const char* interpolationFor (const FadeSpec& s)
    {
        switch (s.shape)
        {
            case FadeSpec::Shape::linear:      return id::linear;
            case FadeSpec::Shape::equalPower:  return id::power;
            case FadeSpec::Shape::sCurve:      return id::bspline;
            case FadeSpec::Shape::exponential:
            case FadeSpec::Shape::dBLinear:    return id::logarithmic;
            case FadeSpec::Shape::points:      return id::linear;
        }
        return id::linear;
    }

    /** "file:///Volumes/Media/Kick%20In.L.wav" */
    juce::String fileUrl (const juce::File& f)
    {
        juce::StringArray parts;
        parts.addTokens (f.getFullPathName().replaceCharacter ('\\', '/'), "/", {});
        juce::String path;
        for (auto& p : parts)
            if (p.isNotEmpty()) path << "/" << juce::URL::addEscapeChars (p, false, true);
        return "file://" + path;
    }

    //==============================================================================
    // A mono WAV, written as Pro Tools reads it: RIFF, fmt (PCM, or IEEE float with a fact chunk), data.
    struct WavFormat { int rate = 48000; int bits = 24; bool isFloat = false; };

    juce::MemoryBlock wavHeader (const WavFormat& f, juce::int64 frames)
    {
        const int bytes = f.bits / 8;
        const auto data = (juce::uint64) frames * (juce::uint64) bytes;
        const int fmtLen = f.isFloat ? 18 : 16;
        const auto riff = 4 + (8 + fmtLen) + (f.isFloat ? 12 : 0) + 8 + data + (data & 1);
        juce::MemoryOutputStream m;
        m.write ("RIFF", 4);  m.writeInt ((int) (juce::uint32) riff);  m.write ("WAVE", 4);
        m.write ("fmt ", 4);  m.writeInt (fmtLen);
        m.writeShort ((short) (f.isFloat ? 3 : 1));
        m.writeShort (1);
        m.writeInt (f.rate);
        m.writeInt (f.rate * bytes);
        m.writeShort ((short) bytes);
        m.writeShort ((short) f.bits);
        if (f.isFloat)
        {
            m.writeShort (0);
            m.write ("fact", 4);  m.writeInt (4);  m.writeInt ((int) (juce::uint32) frames);
        }
        m.write ("data", 4);  m.writeInt ((int) (juce::uint32) data);
        return m.getMemoryBlock();
    }

    constexpr juce::uint64 maxWavData = 0xFFFFFFFFull - 256;

    class MonoWav
    {
    public:
        MonoWav (const juce::File& dest, WavFormat f) : file (dest), temp (dest.getSiblingFile (dest.getFileName() + ".part")), format (f) {}
        ~MonoWav() { out.reset(); if (! closed) temp.deleteFile(); }

        bool open()
        {
            temp.deleteFile();
            out = std::make_unique<juce::FileOutputStream> (temp);
            if (! out->openedOk()) return false;
            const auto h = wavHeader (format, 0);
            return out->write (h.getData(), h.getSize());
        }

        /** Samples as AudioFormatReader::read (int**) gives them: left-justified integers, or float bits. */
        bool writeRaw (const int* s, int n, bool sourceIsFloat)
        {
            if (! room (n)) return false;
            buf.ensureSize ((size_t) n * 4);
            auto* d = static_cast<uint8_t*> (buf.getData());
            size_t k = 0;
            for (int i = 0; i < n; ++i)
            {
                const int v = s[i];
                if (format.isFloat)
                {
                    float x;
                    if (sourceIsFloat) std::memcpy (&x, &v, 4);
                    else x = (float) ((double) v / 2147483648.0);
                    std::memcpy (d + k, &x, 4);
                    k += 4;
                }
                else if (format.bits == 16)
                {
                    const auto x = sourceIsFloat ? fromFloat (v, 32767.0) : (v >> 16);
                    d[k++] = (uint8_t) (x & 0xFF);  d[k++] = (uint8_t) ((x >> 8) & 0xFF);
                }
                else
                {
                    const auto x = sourceIsFloat ? fromFloat (v, 8388607.0) : (v >> 8);
                    d[k++] = (uint8_t) (x & 0xFF);  d[k++] = (uint8_t) ((x >> 8) & 0xFF);  d[k++] = (uint8_t) ((x >> 16) & 0xFF);
                }
            }
            frames += n;
            return out->write (d, k);
        }

        bool writeFloat (const float* s, int n)
        {
            jassert (format.isFloat);
            if (! room (n)) return false;
            frames += n;
            return out->write (s, (size_t) n * 4);
        }

        bool writeSilence (juce::int64 n)
        {
            if (n <= 0) return true;
            if (! room (n)) return false;
            juce::HeapBlock<char> z (65536, true);
            auto bytes = (juce::uint64) n * (juce::uint64) (format.bits / 8);
            frames += n;
            while (bytes > 0)
            {
                const auto c = (size_t) std::min<juce::uint64> (bytes, 65536);
                if (! out->write (z, c)) return false;
                bytes -= c;
            }
            return true;
        }

        bool close()
        {
            if (out == nullptr) return false;
            const auto data = (juce::uint64) frames * (juce::uint64) (format.bits / 8);
            if ((data & 1) != 0 && ! out->writeByte (0)) return false;
            const auto h = wavHeader (format, frames);
            if (! out->setPosition (0) || ! out->write (h.getData(), h.getSize())) return false;
            out->flush();
            const bool ok = ! out->getStatus().failed();
            out.reset();
            if (! ok) return false;
            file.deleteFile();
            if (! temp.moveFileTo (file)) return false;
            closed = true;
            return true;
        }

        juce::int64 getFrames() const { return frames; }
        bool tooLong = false;

    private:
        juce::File file, temp;
        WavFormat format;
        std::unique_ptr<juce::FileOutputStream> out;
        juce::MemoryBlock buf;
        juce::int64 frames = 0;
        bool closed = false;

        bool room (juce::int64 n)
        {
            if ((juce::uint64) (frames + n) * (juce::uint64) (format.bits / 8) > maxWavData) { tooLong = true; return false; }
            return true;
        }

        static int fromFloat (int bits, double scale)
        {
            float x;
            std::memcpy (&x, &bits, 4);
            return (int) std::lround (juce::jlimit (-1.0, 1.0, (double) x) * scale);
        }
    };
}

//==============================================================================
struct AafExporter::Snapshot
{
    struct Clip
    {
        juce::String name;
        juce::File source;
        std::vector<int> channels;                 // source channels the clip plays (empty: all)
        double start = 0, length = 0, offset = 0;  // seconds
        double fadeIn = 0, fadeOut = 0;
        FadeSpec fadeInSpec, fadeOutSpec;
        double gainDb = 0;
        std::vector<gainline::Point> line;         // content seconds, dB
        bool muted = false;
    };

    struct Track
    {
        juce::String name;
        bool muted = false;
        double gain = 1.0, pan = 0.0;       // fader and pan
        double gainL = 1.0, gainR = 1.0;    // what each side plays at (the pan law applied)
        std::vector<Clip> clips;
    };

    struct Marker { double start = 0, length = 0; juce::String name; juce::Colour colour; };

    std::vector<Track> tracks;
    std::vector<Marker> markers;
    std::map<juce::String, int> counts;            // note -> how many

    void count (const juce::String& note) { ++counts[note]; }
};

AafExporter::AafExporter (te::Edit& edit, const AafExportOptions& o)
    : snap (std::make_unique<Snapshot>()), options (o)
{
    formats = &edit.engine.getAudioFileFormatManager().readFormatManager;

    for (auto* t : te::getAudioTracks (edit))
    {
        Snapshot::Track st;
        st.name = t->getName();
        st.muted = t->isMuted (false);
        if (auto* vp = t->getVolumePlugin())
        {
            st.gain = juce::Decibels::decibelsToGain ((double) vp->getVolumeDb(), -1000.0);
            st.pan = vp->getPan();
            float l = 1.0f, r = 1.0f;
            te::getGainsFromVolumeFaderPositionAndPan (vp->getSliderPos(), vp->getPan(), vp->getPanLaw(), l, r);
            st.gainL = l;
            st.gainR = r;
        }

        for (auto* c : t->getClips())
        {
            auto* wc = dynamic_cast<te::WaveAudioClip*> (c);
            if (wc == nullptr) { snap->count ("clips that aren't audio (MIDI and others) aren't part of an AAF and were left out"); continue; }

            Snapshot::Clip sc;
            sc.name = wc->getName();
            sc.source = wc->getOriginalFile();
            const auto pos = wc->getPosition();
            sc.start = pos.getStart().inSeconds();
            sc.length = pos.getLength().inSeconds();
            sc.offset = pos.getOffset().inSeconds();
            for (auto& ci : wc->getActiveChannelConfiguration())
                if (ci.indexInDevice >= 0) sc.channels.push_back (ci.indexInDevice);
            const auto in = fades::effective (*wc, true), out = fades::effective (*wc, false);
            sc.fadeIn = in.first.inSeconds();   sc.fadeInSpec = in.second;
            sc.fadeOut = out.first.inSeconds(); sc.fadeOutSpec = out.second;
            sc.gainDb = wc->getGainDB();
            sc.line = gainline::getPoints (*wc);
            sc.muted = wc->isMuted();

            if (std::abs (wc->getSpeedRatio() - 1.0) > 1.0e-9 || wc->getIsReversed() || wc->getWarpTime() || wc->isLooping()
                || std::abs (wc->getPitchChange()) > 1.0e-6 || wc->getAutoTempo())
                snap->count ("clips are stretched, reversed, warped, looped or pitch-shifted; their unprocessed audio was exported");
            if (std::abs (wc->getPan()) > 1.0e-4)
                snap->count ("clips have clip pan, which an AAF can't carry (its pan is per track)");
            if ((sc.fadeIn > 0 && sc.fadeInSpec.shape == FadeSpec::Shape::points) || (sc.fadeOut > 0 && sc.fadeOutSpec.shape == FadeSpec::Shape::points))
                snap->count ("clips have custom fade curves, exported as linear fades");
            if (sc.length > 0) st.clips.push_back (std::move (sc));
        }
        if (! st.clips.empty()) snap->tracks.push_back (std::move (st));
    }

    for (auto* m : edit.getMarkerManager().getMarkers())
    {
        const auto p = m->getPosition();
        snap->markers.push_back ({ p.getStart().inSeconds(), p.getLength().inSeconds(), m->getName(), m->getColour() });
    }
}

AafExporter::~AafExporter() = default;

juce::String AafExportReport::summary() const
{
    juce::String s;
    s << tracks << " track" << (tracks == 1 ? "" : "s");
    if (aafTracks != tracks) s << " (" << aafTracks << " AAF tracks)";
    s << ", " << clips << " clip" << (clips == 1 ? "" : "s");
    if (fades > 0) s << ", " << fades << " fade" << (fades == 1 ? "" : "s");
    if (crossfades > 0) s << ", " << crossfades << " crossfade" << (crossfades == 1 ? "" : "s");
    if (gainLines > 0) s << ", " << gainLines << " clip gain line" << (gainLines == 1 ? "" : "s");
    if (markers > 0) s << ", " << markers << " marker" << (markers == 1 ? "" : "s");
    s << ", " << mediaFiles << " media file" << (mediaFiles == 1 ? "" : "s");
    if (mediaBytes > 0) s << " (" << juce::File::descriptionOfSizeInBytes (mediaBytes) << ")";
    return s;
}

//==============================================================================
namespace
{
    using Snap = AafExporter::Snapshot;

    struct Media
    {
        juce::File source;
        int channel = 0;                     // source channel
        juce::String name;                   // "Kick In.L"
        juce::File file;                     // the WAV (linked), or its temporary copy (embedded)
        juce::File locatorFile;              // where the AAF says the media is
        WavFormat format;
        juce::int64 frames = 0, needed = 0;  // at the export rate
        bool offline = false;
        MobId master = MobId::make(), sourceMob = MobId::make();
    };

    struct Source
    {
        juce::File file;
        juce::String base;                   // its media's name, unique in the export
        int numChannels = 0;                 // 0: unreadable
        double rate = 0;
        juce::int64 length = 0;              // source samples
        bool isFloat = false;
        int bits = 24;
        std::vector<size_t> media;           // indices into the media list, in channel order
    };

    /** One clip, in samples at the export rate, as placed in a lane. */
    struct Placed
    {
        const Snap::Clip* clip = nullptr;
        std::vector<int> channels;           // resolved source channels
        juce::int64 start = 0, end = 0, offset = 0, fadeIn = 0, fadeOut = 0;
        int xfadeFrom = -1;                  // index (in the lane) of the clip it crossfades from
        bool xfadeOut = false;
        std::vector<std::pair<double, double>> line;   // (0..1 over the clip, dB)
    };

    //==============================================================================
    class Builder
    {
    public:
        aafw::File f;
        Ptr content, dictionary;
        const int rate;
        juce::Time now = juce::Time::getCurrentTime();

        explicit Builder (int sampleRate) : rate (sampleRate)
        {
            aafmodel::TypeDef rgb { aafmodel::Kind::record, "RGBColor", id::rgbColor };
            rgb.members = { { "red", id::uint16Type }, { "green", id::uint16Type }, { "blue", id::uint16Type } };
            f.addExtensionType (rgb);
            f.addExtensionProperty ("Component", "ComponentAttributeList", id::componentAttributeList, id::taggedValueVector);
            f.addExtensionProperty ("TimelineMobSlot", "TimelineMobAttributeList", id::timelineMobAttributeList, id::taggedValueVector);
            f.addExtensionProperty ("CommentMarker", "CommentMarkerColor", id::commentMarkerColor, id::rgbColor);

            content = f.create ("ContentStorage");
            dictionary = f.create ("Dictionary");
            // Both sets are written even when empty: LibAAF and others expect them
            f.declareSet (*content, "Mobs");
            f.declareSet (*content, "EssenceData");
        }

        //------------------------------------------------------------------------------
        // Definitions, added once each when first used
        std::set<juce::String> defined;

        Ptr definition (const juce::String& cls, const juce::String& setName, const char* auid, const juce::String& name)
        {
            if (! defined.insert (auid).second) return {};
            auto d = f.create (cls);
            f.set (*d, "Identification", key (auid));
            f.set (*d, "Name", enc::utf16 (name));
            f.set (*d, "Description", enc::utf16 (name));
            f.addToSet (*dictionary, setName, d, key (auid));
            return d;
        }

        void dataDef (const char* auid, const char* name) { definition ("DataDefinition", "DataDefinitions", auid, name); }
        void interpolationDef (const char* auid, const char* name) { definition ("InterpolationDefinition", "InterpolationDefinitions", auid, name); }

        void parameterDef (const char* auid, const char* name)
        {
            if (auto d = definition ("ParameterDefinition", "ParameterDefinitions", auid, name))
                f.setWeak (*d, "Type", key (id::rationalType));
        }

        void operationDef (const char* auid, const char* name, int inputs)
        {
            dataDef (id::soundData, "Sound");
            if (auto d = definition ("OperationDefinition", "OperationDefinitions", auid, name))
            {
                f.setWeak (*d, "DataDefinition", key (id::soundData));
                f.set (*d, "IsTimeWarp", enc::boolean (false));
                f.set (*d, "NumberInputs", enc::i32 (inputs));
            }
        }

        void containerDef()
        {
            if (auto d = definition ("ContainerDefinition", "ContainerDefinitions", id::aafContainer, "AAF"))
                f.set (*d, "EssenceIsIdentified", enc::boolean (true));
        }

        void interpolation (const char* auid)
        {
            const juce::String a (auid);
            interpolationDef (auid, a == id::linear ? "Linear" : a == id::power ? "Power" : a == id::bspline ? "BSpline" : "Log");
        }

        //------------------------------------------------------------------------------
        // Components
        Ptr component (const juce::String& cls, const char* data, juce::int64 length)
        {
            auto c = f.create (cls);
            f.setWeak (*c, "DataDefinition", key (data));
            if (length >= 0) f.set (*c, "Length", enc::i64 (length));
            return c;
        }

        Ptr filler (juce::int64 length) { dataDef (id::soundData, "Sound"); return component ("Filler", id::soundData, length); }

        Ptr sourceClip (const MobId* mob, juce::uint32 slot, juce::int64 start, juce::int64 length)
        {
            dataDef (id::soundData, "Sound");
            auto c = component ("SourceClip", id::soundData, length);
            f.set (*c, "SourceID", enc::mobId (mob != nullptr ? *mob : MobId {}));
            f.set (*c, "SourceMobSlotID", enc::u32 (mob != nullptr ? slot : 0));
            f.set (*c, "StartTime", enc::i64 (start));
            return c;
        }

        Ptr constant (const char* param, double value)
        {
            auto p = f.create ("ConstantValue");
            f.set (*p, "Definition", key (param));
            f.set (*p, "Value", enc::indirect (Auid::parse (id::rationalType), rationalOf (value)));
            return p;
        }

        /** points: (time 0..1, value) */
        Ptr varying (const char* param, const char* interp, const std::vector<std::pair<double, double>>& points, juce::int64 timeScale)
        {
            interpolation (interp);
            auto p = f.create ("VaryingValue");
            f.set (*p, "Definition", key (param));
            f.setWeak (*p, "Interpolation", key (interp));
            const auto den = (int) juce::jlimit ((juce::int64) 1, (juce::int64) (1 << 30), timeScale);
            for (auto& [t, v] : points)
            {
                auto cp = f.create ("ControlPoint");
                f.set (*cp, "Value", enc::indirect (Auid::parse (id::rationalType), rationalOf (v)));
                f.set (*cp, "Time", enc::rational ((int) std::llround (juce::jlimit (0.0, 1.0, t) * den), den));
                f.append (*p, "PointList", cp);
            }
            return p;
        }

        Ptr operation (const char* op, juce::int64 length, Ptr input, Ptr parameter)
        {
            auto g = component ("OperationGroup", id::soundData, length);
            f.setWeak (*g, "Operation", key (op));
            if (input != nullptr) f.append (*g, "InputSegments", input);
            if (parameter != nullptr) f.append (*g, "Parameters", parameter);
            return g;
        }

        Ptr gain (Ptr input, juce::int64 length, double amplitude)
        {
            operationDef (id::gainOp, "Mono Audio Gain", 1);
            parameterDef (id::amplitudeParam, "Amplitude");
            return operation (id::gainOp, length, input, constant (id::amplitudeParam, amplitude));
        }

        Ptr gainLine (Ptr input, juce::int64 length, const std::vector<std::pair<double, double>>& pointsDb)
        {
            operationDef (id::gainOp, "Mono Audio Gain", 1);
            parameterDef (id::amplitudeParam, "Amplitude");
            std::vector<std::pair<double, double>> amp;
            for (auto& [t, db] : pointsDb) amp.push_back ({ t, db <= -144.0 ? 0.0 : juce::Decibels::decibelsToGain (db, -1000.0) });
            return operation (id::gainOp, length, input, varying (id::amplitudeParam, id::linear, amp, length));
        }

        Ptr pan (Ptr input, juce::int64 length, double position01)
        {
            operationDef (id::panOp, "Mono Audio Pan", 1);
            parameterDef (id::panParam, "Pan");
            return operation (id::panOp, length, input, constant (id::panParam, position01));
        }

        Ptr transition (juce::int64 length, juce::int64 cutPoint, const char* interp)
        {
            operationDef (id::dissolveOp, "Mono Audio Dissolve", 2);
            parameterDef (id::levelParam, "Level");
            auto t = component ("Transition", id::soundData, length);
            f.setStrong (*t, "OperationGroup", operation (id::dissolveOp, length, nullptr,
                                                          varying (id::levelParam, interp, { { 0.0, 0.0 }, { 1.0, 1.0 } }, 1000000)));
            f.set (*t, "CutPoint", enc::i64 (cutPoint));
            return t;
        }

        Ptr tagged (const juce::String& name, int value)
        {
            auto tv = f.create ("TaggedValue");
            f.set (*tv, "Name", enc::utf16 (name));
            f.set (*tv, "Value", enc::indirect (Auid::parse (id::int32Type), enc::i32 (value)));
            return tv;
        }

        /** A disabled clip as Media Composer writes it: silence selected, the clip as the alternate. */
        Ptr muted (Ptr segment, juce::int64 length)
        {
            auto s = component ("Selector", id::soundData, length);
            f.setStrong (*s, "Selected", filler (length));
            f.append (*s, "Alternates", segment);
            f.append (*s, "ComponentAttributeList", tagged ("_DISABLE_CLIP_FLAG", 1));
            return s;
        }

        //------------------------------------------------------------------------------
        // Mobs
        Ptr mob (const juce::String& cls, const MobId& mobId, const juce::String& name)
        {
            auto m = f.create (cls);
            f.set (*m, "MobID", enc::mobId (mobId));
            f.set (*m, "Name", enc::utf16 (name));
            f.set (*m, "LastModified", enc::timestamp (now));
            f.set (*m, "CreationTime", enc::timestamp (now));
            f.addToSet (*content, "Mobs", m, enc::mobId (mobId));
            return m;
        }

        Ptr timelineSlot (Object& mobObj, juce::uint32 slotId, const juce::String& name, juce::uint32 physical, int num, int den, Ptr segment)
        {
            auto s = f.create ("TimelineMobSlot");
            f.set (*s, "SlotID", enc::u32 (slotId));
            if (name.isNotEmpty()) f.set (*s, "SlotName", enc::utf16 (name));
            if (physical > 0) f.set (*s, "PhysicalTrackNumber", enc::u32 (physical));
            f.set (*s, "EditRate", enc::rational (num, den));
            f.set (*s, "Origin", enc::i64 (0));
            f.setStrong (*s, "Segment", segment);
            f.append (mobObj, "Slots", s);
            return s;
        }

        void addMedia (const Media& m, bool embed)
        {
            containerDef();
            dataDef (id::soundData, "Sound");

            auto master = mob ("MasterMob", m.master, m.name);
            timelineSlot (*master, 1, m.name, 1, rate, 1, sourceClip (&m.sourceMob, 1, 0, m.frames));

            auto src = mob ("SourceMob", m.sourceMob, m.locatorFile.getFileName());
            auto d = f.create ("WAVEDescriptor");
            f.set (*d, "SampleRate", enc::rational (rate, 1));
            f.set (*d, "Length", enc::i64 (m.frames));
            f.setWeak (*d, "ContainerFormat", key (id::aafContainer));
            f.set (*d, "Summary", wavHeader (m.format, m.frames));
            if (! embed || m.offline)
            {
                auto loc = f.create ("NetworkLocator");
                f.set (*loc, "URLString", enc::utf16 (fileUrl (m.locatorFile)));
                f.append (*d, "Locator", loc);
            }
            f.setStrong (*src, "EssenceDescription", d);
            timelineSlot (*src, 1, {}, 1, rate, 1, sourceClip (nullptr, 0, 0, m.frames));

            if (embed && ! m.offline)
            {
                auto ed = f.create ("EssenceData");
                f.set (*ed, "MobID", enc::mobId (m.sourceMob));
                f.setStream (*ed, "Data", m.file, 0, m.file.getSize());
                f.addToSet (*content, "EssenceData", ed, enc::mobId (m.sourceMob));
            }
        }

        bool write (const juce::File& dest, const juce::String& productVersion, juce::String& error)
        {
            auto ident = f.create ("Identification");
            f.set (*ident, "CompanyName", enc::utf16 ("Tonkori"));
            f.set (*ident, "ProductName", enc::utf16 ("Tonkori DAW"));
            f.set (*ident, "ProductVersionString", enc::utf16 (productVersion.isNotEmpty() ? productVersion : juce::String ("0.5")));
            f.set (*ident, "ProductID", key (id::product));
            f.set (*ident, "Date", enc::timestamp (now));
            f.set (*ident, "GenerationAUID", enc::auid (Auid::random()));
            f.set (*ident, "Platform", enc::utf16 (juce::SystemStats::getOperatingSystemName()));
            // ProductVersion and ToolkitVersion records: major, minor, tertiary, patch level (UInt16), release type (UInt8)
            auto version = [] (int major, int minor, int tertiary, int patch)
            {
                juce::MemoryOutputStream m;
                for (auto v : { major, minor, tertiary, patch }) m.writeShort ((short) v);
                m.writeByte (1);                                   // VersionReleased
                return m.getMemoryBlock();
            };
            juce::StringArray nums;
            nums.addTokens (productVersion.upToFirstOccurrenceOf ("(", false, false).trim(), ".", {});
            const auto build = productVersion.fromFirstOccurrenceOf ("build", false, true).getIntValue();
            f.set (*ident, "ProductVersion", version (nums[0].getIntValue(), nums[1].getIntValue(), nums[2].getIntValue(), build));
            f.set (*ident, "ToolkitVersion", version (1, 0, 0, 0));

            auto h = f.create ("Header");
            f.set (*h, "ByteOrder", enc::i16 (0x4949));
            f.set (*h, "LastModified", enc::timestamp (now));
            f.set (*h, "Version", juce::MemoryBlock ("\x01\x02", 2));
            f.set (*h, "ObjectModelVersion", enc::u32 (1));
            f.set (*h, "OperationalPattern", key (id::editProtocol));
            f.set (*h, "EssenceContainers", key (id::aafContainer));
            f.setStrong (*h, "Content", content);
            f.setStrong (*h, "Dictionary", dictionary);
            f.append (*h, "IdentificationList", ident);
            f.header = h;
            return f.write (dest, error);
        }
    };
}

//==============================================================================
bool AafExporter::run (const std::function<bool (double)>& progress)
{
    report = {};
    const int rate = juce::jmax (8000, options.sampleRate);
    const auto& tcRate = tc::rate (options.rateIndex);
    const auto tcFrames = juce::jmax ((juce::int64) 0, tc::framesFromSeconds (options.timecodeStartSeconds, tcRate));
    // the timecode track starts on a frame; clips keep their exact place relative to the session's start
    const double shift = juce::jmax (0.0, options.timecodeStartSeconds - tc::secondsFromFrames (tcFrames, tcRate));
    auto samples = [rate] (double seconds) { return (juce::int64) std::llround (seconds * rate); };

    const auto dest = options.destination;
    const auto destName = dest.getFileNameWithoutExtension();
    report.mediaFolder = dest.getSiblingFile (destName + " Media");
    const auto workFolder = options.embedMedia ? dest.getSiblingFile ("." + destName + " media (writing)") : report.mediaFolder;
    const bool createdFolder = ! workFolder.isDirectory();
    std::vector<juce::File> written;

    auto fail = [&] (const juce::String& why)
    {
        report.error = why;
        for (auto& w : written) w.deleteFile();
        if (createdFolder || options.embedMedia) workFolder.deleteRecursively();
        return false;
    };

    //------------------------------------------------------------------------------
    // 1. sources and the mono media each clip channel needs
    std::map<juce::String, Source> sources;
    std::vector<Media> media;
    std::map<std::pair<juce::String, int>, size_t> mediaOf;
    std::set<juce::String> names;

    for (auto& t : snap->tracks)
        for (auto& c : t.clips)
        {
            const auto key = c.source.getFullPathName();
            auto [it, isNew] = sources.try_emplace (key);
            auto& s = it->second;
            if (isNew)
            {
                s.file = c.source;
                auto base = juce::File::createLegalFileName (c.source.getFileNameWithoutExtension());
                if (base.isEmpty()) base = "Audio";
                s.base = base;
                for (int n = 2; names.count (s.base.toLowerCase()) > 0; ++n) s.base = base + " " + juce::String (n);
                names.insert (s.base.toLowerCase());
                if (std::unique_ptr<juce::AudioFormatReader> r { c.source.existsAsFile() ? formats->createReaderFor (c.source) : nullptr })
                {
                    s.numChannels = (int) r->numChannels;
                    s.rate = r->sampleRate;
                    s.length = r->lengthInSamples;
                    s.isFloat = r->usesFloatingPointData;
                    s.bits = (int) r->bitsPerSample;
                }
            }
            std::vector<int> chans = c.channels;
            if (chans.empty()) for (int k = 0; k < juce::jmax (1, s.numChannels); ++k) chans.push_back (k);
            const int sourceChannels = juce::jmax (1, s.numChannels, *std::max_element (chans.begin(), chans.end()) + 1);
            const auto needed = samples (c.offset + c.length) + 1;

            for (auto ch : chans)
            {
                auto [mit, made] = mediaOf.try_emplace ({ key, ch }, media.size());
                if (made)
                {
                    Media m;
                    m.source = c.source;
                    m.channel = ch;
                    m.name = s.base + (sourceChannels == 1 ? juce::String() : sourceChannels == 2 ? juce::String (ch == 0 ? ".L" : ".R")
                                                                                           : ".A" + juce::String (ch + 1));
                    m.locatorFile = report.mediaFolder.getChildFile (m.name + ".wav");
                    m.file = workFolder.getChildFile (m.name + ".wav");
                    const bool resampled = s.numChannels > 0 && std::abs (s.rate - rate) > 0.5;
                    m.format.rate = rate;
                    m.format.isFloat = resampled || s.isFloat || s.bits > 24;
                    m.format.bits = m.format.isFloat ? 32 : (s.bits <= 16 ? 16 : 24);
                    m.offline = s.numChannels == 0 || ch >= s.numChannels;
                    s.media.push_back (media.size());
                    media.push_back (std::move (m));
                }
                media[mit->second].needed = juce::jmax (media[mit->second].needed, needed);
            }
        }

    // 2. write the media: one pass per source, all its channels at once
    juce::int64 totalWork = 1, done = 0;
    for (auto& [k, s] : sources) totalWork += juce::jmax ((juce::int64) 0, s.length);
    const double mediaShare = options.embedMedia ? 0.6 : 0.9;

    if (! workFolder.isDirectory() && ! workFolder.createDirectory())
        return fail ("can't create the folder " + workFolder.getFullPathName());

    for (auto& [k, s] : sources)
    {
        std::vector<size_t> live;
        for (auto i : s.media) if (! media[i].offline) live.push_back (i);
        if (live.empty())
        {
            for (auto i : s.media) { media[i].frames = juce::jmax ((juce::int64) 1, media[i].needed); }
            continue;
        }

        std::unique_ptr<juce::AudioFormatReader> r (formats->createReaderFor (s.file));
        if (r == nullptr)
        {
            for (auto i : s.media) { media[i].offline = true; media[i].frames = juce::jmax ((juce::int64) 1, media[i].needed); }
            continue;
        }

        std::vector<std::unique_ptr<MonoWav>> wavs;
        for (auto i : live)
        {
            wavs.push_back (std::make_unique<MonoWav> (media[i].file, media[i].format));
            if (! wavs.back()->open()) return fail ("can't write " + media[i].file.getFullPathName());
            written.push_back (media[i].file);
        }

        const int nch = (int) r->numChannels;
        const int block = 65536;
        const bool resample = std::abs (r->sampleRate - rate) > 0.5;
        bool ok = true;

        if (! resample)
        {
            // a buffer for every channel: not every reader skips channels it isn't given
            std::vector<juce::HeapBlock<int>> bufs ((size_t) nch);
            std::vector<int*> dest ((size_t) nch, nullptr);
            for (int ch = 0; ch < nch; ++ch) { bufs[(size_t) ch].allocate (block, true); dest[(size_t) ch] = bufs[(size_t) ch].get(); }
            for (juce::int64 pos = 0; ok && pos < s.length; pos += block)
            {
                const int n = (int) juce::jmin ((juce::int64) block, s.length - pos);
                ok = r->read (dest.data(), nch, pos, n, false);
                for (size_t w = 0; ok && w < live.size(); ++w)
                    ok = wavs[w]->writeRaw (dest[(size_t) media[live[w]].channel], n, r->usesFloatingPointData);
                done += n;
                if (progress && ! progress (mediaShare * (double) done / (double) totalWork)) return fail ("cancelled");
            }
        }
        else
        {
            src::Resampler rs;
            if (! rs.prepare ((int) std::lround (r->sampleRate), rate, (int) live.size()))
                return fail ("can't convert " + s.file.getFileName() + " from " + juce::String (r->sampleRate) + " Hz");
            juce::AudioBuffer<float> buf (nch, block);
            std::vector<std::vector<float>> out (live.size());
            std::vector<const float*> in (live.size());
            auto flush = [&]
            {
                for (size_t w = 0; ok && w < live.size(); ++w) ok = wavs[w]->writeFloat (out[w].data(), (int) out[w].size());
                for (auto& v : out) v.clear();
            };
            for (juce::int64 pos = 0; ok && pos < s.length; pos += block)
            {
                const int n = (int) juce::jmin ((juce::int64) block, s.length - pos);
                buf.clear();
                ok = r->read (&buf, 0, n, pos, true, true);
                for (size_t w = 0; w < live.size(); ++w) in[w] = buf.getReadPointer (media[live[w]].channel);
                rs.process (in.data(), n, out);
                flush();
                done += n;
                if (progress && ! progress (mediaShare * (double) done / (double) totalWork)) return fail ("cancelled");
            }
            if (ok) { rs.finish (out); flush(); }
        }

        for (size_t w = 0; w < live.size(); ++w)
        {
            auto& m = media[live[w]];
            if (ok) ok = wavs[w]->writeSilence (m.needed - wavs[w]->getFrames());   // clips that run past the source's end
            if (! ok)
            {
                if (wavs[w]->tooLong) return fail (s.file.getFileName() + " is too long for a WAV file at this rate (over 4 GB per channel)");
                return fail ("couldn't write " + m.file.getFileName() + " (disk full?)");
            }
            m.frames = wavs[w]->getFrames();
            if (! wavs[w]->close()) return fail ("couldn't finish " + m.file.getFileName() + " (disk full?)");
            ++report.mediaFiles;
            report.mediaBytes += m.file.getSize();
        }
        for (auto i : s.media) if (media[i].offline) media[i].frames = juce::jmax ((juce::int64) 1, media[i].needed);
    }

    for (auto& m : media) if (m.offline) ++report.offline;
    if (report.offline > 0)
        report.notes.add (juce::String (report.offline) + " media channel" + (report.offline == 1 ? " was" : "s were")
                          + " missing; the clips are in the AAF, offline, pointing at " + report.mediaFolder.getFileName());

    //------------------------------------------------------------------------------
    // 3. the composition
    try
    {
        Builder b (rate);
        for (auto& m : media) b.addMedia (m, options.embedMedia);

        b.dataDef (id::soundData, "Sound");
        b.dataDef (id::timecodeData, "Timecode");
        auto comp = b.mob ("CompositionMob", MobId::make(), destName);
        b.f.set (*comp, "UsageCode", key (id::topLevel));

        // the timecode track first, as editors list it: the session's rate and start
        auto tcSeg = b.f.create ("Timecode");
        b.f.setWeak (*tcSeg, "DataDefinition", key (id::timecodeData));
        b.f.set (*tcSeg, "Start", enc::i64 (tcFrames));
        b.f.set (*tcSeg, "FPS", enc::u16 (tcRate.nominal));
        b.f.set (*tcSeg, "Drop", enc::boolean (tcRate.drop));
        b.timelineSlot (*comp, 1, "TC1", 0, tcRate.num, tcRate.den, tcSeg);

        juce::uint32 slotId = 2, physical = 1;
        juce::int64 compLength = 0;

        for (auto& t : snap->tracks)
        {
            // positions in samples, with fades clamped to the clip
            std::vector<Placed> clips;
            for (auto& c : t.clips)
            {
                Placed p;
                p.clip = &c;
                p.start = samples (c.start + shift);
                p.end = samples (c.start + c.length + shift);
                p.offset = juce::jmax ((juce::int64) 0, samples (c.offset));
                if (p.end <= p.start) continue;
                const auto len = p.end - p.start;
                p.fadeIn = juce::jlimit ((juce::int64) 0, len, samples (c.fadeIn));
                p.fadeOut = juce::jlimit ((juce::int64) 0, len, samples (c.fadeOut));
                if (p.fadeIn + p.fadeOut > len)
                {
                    const double k = (double) len / (double) (p.fadeIn + p.fadeOut);
                    p.fadeIn = (juce::int64) std::floor ((double) p.fadeIn * k);
                    p.fadeOut = juce::jmin (len - p.fadeIn, (juce::int64) std::floor ((double) p.fadeOut * k));
                }
                const auto& s = sources[c.source.getFullPathName()];
                p.channels = c.channels;
                if (p.channels.empty()) for (int k = 0; k < juce::jmax (1, s.numChannels); ++k) p.channels.push_back (k);

                // the gain line over the clip: (0..1, dB), with points no more than 1 dB apart
                if (! c.line.empty())
                {
                    const double a = c.offset, z = c.offset + c.length;
                    std::vector<std::pair<double, double>> raw { { a, gainline::dbAt (c.line, a) } };
                    for (auto& pt : c.line) if (pt.t > a && pt.t < z) raw.push_back ({ pt.t, pt.db });
                    raw.push_back ({ z, gainline::dbAt (c.line, z) });
                    for (size_t i = 0; i < raw.size(); ++i)
                    {
                        if (i > 0)
                        {
                            const auto& [t0, d0] = raw[i - 1];
                            const auto& [t1, d1] = raw[i];
                            const int steps = juce::jlimit (1, 64, (int) std::ceil (std::abs (d1 - d0)));
                            for (int k = 1; k < steps; ++k)
                            {
                                const double f = (double) k / steps;
                                p.line.push_back ({ (t0 + (t1 - t0) * f - a) / (z - a), d0 + (d1 - d0) * f });
                            }
                        }
                        p.line.push_back ({ (raw[i].first - a) / (z - a), raw[i].second });
                    }
                }
                clips.push_back (std::move (p));
            }
            if (clips.empty()) continue;
            std::stable_sort (clips.begin(), clips.end(), [] (const Placed& x, const Placed& y) { return x.start != y.start ? x.start < y.start : x.end < y.end; });

            // lanes: a clip goes after the lane's last clip if it starts after it ends, or crossfades with it
            std::vector<std::vector<Placed>> lanes;
            for (auto& p : clips)
            {
                bool placed = false;
                for (auto& lane : lanes)
                {
                    auto& last = lane.back();
                    if (last.end <= p.start) { lane.push_back (p); placed = true; break; }
                    const auto overlap = last.end - p.start;
                    if (! last.xfadeOut && ! last.clip->muted && ! p.clip->muted && p.end > last.end
                        && std::abs (last.fadeOut - overlap) <= 1 && std::abs (p.fadeIn - overlap) <= 1)
                    {
                        last.fadeOut = overlap;
                        last.xfadeOut = true;
                        p.fadeIn = overlap;
                        p.xfadeFrom = (int) lane.size() - 1;
                        lane.push_back (p);
                        placed = true;
                        ++report.crossfades;
                        break;
                    }
                }
                if (! placed) lanes.push_back ({ p });
            }

            ++report.tracks;
            int channels = 1;
            for (auto& p : clips) channels = juce::jmax (channels, (int) p.channels.size());
            if (channels > 2 && std::abs (t.pan) > 1.0e-4)
                report.notes.addIfNotAlreadyThere ("Pan on tracks with more than two channels isn't carried (" + t.name + ")");

            for (auto& p : clips)
            {
                report.clips += 1;
                if (p.clip->muted) ++report.mutedClips;
                if (std::abs (p.clip->gainDb) > 1.0e-4) ++report.clipGains;
                if (! p.line.empty()) ++report.gainLines;
            }

            for (size_t l = 0; l < lanes.size(); ++l)
            {
                auto& lane = lanes[l];
                for (auto& p : lane)
                {
                    if (p.fadeIn > 0 && p.xfadeFrom < 0) ++report.fades;
                    if (p.fadeOut > 0 && ! p.xfadeOut) ++report.fades;
                }

                for (int k = 0; k < channels; ++k)
                {
                    // the source channel each lane clip plays on this track channel (-1: none)
                    auto channelFor = [&] (const Placed& p) -> int
                    {
                        const int c = (int) p.channels.size();
                        if (c == channels) return p.channels[(size_t) k];
                        if (c == 1 && channels == 2) return p.channels[0];      // mono on a stereo track plays on both sides
                        return k < c ? p.channels[(size_t) k] : -1;
                    };

                    auto seq = b.component ("Sequence", id::soundData, 0);
                    juce::int64 cursor = 0, trailing = 0;
                    int previous = -1;                         // lane index of the last clip on this channel
                    bool any = false;

                    for (int i = 0; i < (int) lane.size(); ++i)
                    {
                        const auto& p = lane[(size_t) i];
                        const int ch = channelFor (p);
                        if (ch < 0) continue;
                        any = true;
                        const auto& m = media[mediaOf[{ p.clip->source.getFullPathName(), ch }]];
                        const auto len = p.end - p.start;

                        if (p.xfadeFrom >= 0 && p.xfadeFrom == previous)
                        {
                            b.f.append (*seq, "Components", b.transition (p.fadeIn, p.fadeIn / 2, interpolationFor (p.clip->fadeInSpec)));
                            cursor -= p.fadeIn;
                        }
                        else
                        {
                            // a clip that crossfades in from a clip missing on this channel just fades in
                            const auto fin = p.fadeIn;
                            const auto gap = p.start - cursor + fin;
                            if (gap > 0) { b.f.append (*seq, "Components", b.filler (gap)); cursor += gap; }
                            if (fin > 0)
                            {
                                b.f.append (*seq, "Components", b.transition (fin, 0, interpolationFor (p.clip->fadeInSpec)));
                                cursor -= fin;
                            }
                        }

                        Ptr segment = b.sourceClip (&m.master, 1, p.offset, len);
                        if (! p.line.empty()) segment = b.gainLine (segment, len, p.line);
                        if (std::abs (p.clip->gainDb) > 1.0e-4) segment = b.gain (segment, len, juce::Decibels::decibelsToGain (p.clip->gainDb, -1000.0));
                        if (p.clip->muted) segment = b.muted (segment, len);
                        b.f.append (*seq, "Components", segment);
                        cursor += len;
                        trailing = 0;

                        // its fade-out, unless the next clip on this channel crossfades from it
                        bool xfadeNext = false;
                        for (int j = i + 1; j < (int) lane.size(); ++j)
                            if (channelFor (lane[(size_t) j]) >= 0) { xfadeNext = lane[(size_t) j].xfadeFrom == i; break; }
                        if (! xfadeNext && p.fadeOut > 0)
                        {
                            b.f.append (*seq, "Components", b.transition (p.fadeOut, p.fadeOut, interpolationFor (p.clip->fadeOutSpec)));
                            cursor -= p.fadeOut;
                            trailing = p.fadeOut;
                        }
                        previous = i;
                    }
                    if (! any) continue;
                    if (trailing > 0) { b.f.append (*seq, "Components", b.filler (trailing)); cursor += trailing; }
                    b.f.set (*seq, "Length", enc::i64 (cursor));
                    compLength = juce::jmax (compLength, cursor);

                    // track level: stereo pairs hard left and right with the session's balance in
                    // their levels; mono tracks with their pan
                    // An AAF track's level is what its louder side plays at, so a mono track's level
                    // takes in the session's pan law
                    Ptr top = seq;
                    double level = channels == 1 ? juce::jmax (t.gainL, t.gainR) : t.gain, position = (t.pan + 1.0) * 0.5;
                    bool panned = channels == 1 && std::abs (t.pan) > 1.0e-4;
                    if (channels == 2)
                    {
                        level = k == 0 ? t.gainL : t.gainR;
                        position = k == 0 ? 0.0 : 1.0;
                        panned = true;
                    }
                    if (panned) top = b.pan (top, cursor, position);
                    if (std::abs (level - 1.0) > 1.0e-6) top = b.gain (top, cursor, level);

                    juce::String name = t.name.isNotEmpty() ? t.name : juce::String ("Audio");
                    if (l > 0) name << " (" << (int) l + 1 << ")";
                    if (channels == 2) name << (k == 0 ? ".L" : ".R");
                    else if (channels > 2) name << ".A" << (k + 1);

                    auto slot = b.timelineSlot (*comp, slotId++, name, physical++, rate, 1, top);
                    if (t.muted) b.f.append (*slot, "TimelineMobAttributeList", b.tagged ("AudioMixerCompMute", 1));
                    ++report.aafTracks;
                }
            }
        }

        b.f.set (*tcSeg, "Length", enc::i64 ((juce::int64) std::ceil ((double) compLength / rate * tcRate.fps()) + 1));

        // markers
        if (! snap->markers.empty())
        {
            b.dataDef (id::markerData, "DescriptiveMetadata");
            auto seq = b.component ("Sequence", id::markerData, -1);
            for (auto& mk : snap->markers)
            {
                auto d = b.component ("DescriptiveMarker", id::markerData, mk.length > 0 ? samples (mk.length) : -1);
                b.f.set (*d, "Position", enc::i64 (samples (mk.start + shift)));
                b.f.set (*d, "Comment", enc::utf16 (mk.name));
                juce::MemoryOutputStream rgb;
                for (auto c : { mk.colour.getRed(), mk.colour.getGreen(), mk.colour.getBlue() }) rgb.writeShort ((short) (c * 257));
                b.f.set (*d, "CommentMarkerColor", rgb.getMemoryBlock());
                b.f.append (*seq, "Components", d);
                ++report.markers;
            }
            auto ev = b.f.create ("EventMobSlot");
            b.f.set (*ev, "SlotID", enc::u32 (slotId++));
            b.f.set (*ev, "SlotName", enc::utf16 ("Markers"));
            b.f.set (*ev, "EditRate", enc::rational (rate, 1));
            b.f.setStrong (*ev, "Segment", seq);
            b.f.append (*comp, "Slots", ev);
        }

        if (progress && ! progress (mediaShare)) return fail ("cancelled");
        juce::String error;
        if (! b.write (dest, options.productVersion, error)) return fail ("couldn't write the AAF: " + error);
        if (progress) progress (1.0);
    }
    catch (const std::exception& e)
    {
        return fail (e.what());
    }

    if (options.embedMedia)
    {
        workFolder.deleteRecursively();
        report.mediaFolder = juce::File();
        report.mediaBytes = dest.getSize();
    }
    for (auto& [note, n] : snap->counts) report.notes.add (juce::String (n) + " " + note);
    report.ok = true;
    return true;
}
}
