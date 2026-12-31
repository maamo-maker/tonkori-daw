#pragma once

#include "notes/Settle.h"
#include "notes/Voices.h"

/*  What was found in a recording, kept in a file, so that opening it again reads instead of listening again. The file is named after
    the sound itself (its length, its rate and a mark made of its samples) and the version of the detector: another recording, a
    changed one, or a newer detector does not find it. */
namespace tonkori::notes
{
    class AnalysisStore
    {
    public:
        explicit AnalysisStore (juce::File folderToUse, juce::int64 mostBytes = (juce::int64) 1 << 30) : folder (std::move (folderToUse)), most (mostBytes) {}

        /** The one all of the app shares, and the note editor's plug-in in any host: in the Mac's caches, since it can all be made again. */
        static AnalysisStore usual()
        {
            if (const auto there = juce::SystemStats::getEnvironmentVariable ("TONKORI_NOTES_KEPT", {}); there.isNotEmpty()) return AnalysisStore (juce::File (there));
            return AnalysisStore (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Caches").getChildFile ("Tonkori").getChildFile ("Notes"));
        }

        /** A mark of the sound: all of a short one, and 512 places spread over a long one. False if stopped. */
        static bool markOf (const MonoSource& x, double fs, juce::String& mark, const KeepGoing& keepGoing = {})
        {
            juce::uint64 h = 14695981039346656037ull;
            auto mix = [&h] (juce::uint64 v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 32; };
            mix ((juce::uint64) x.length); mix ((juce::uint64) std::llround (fs * 1000.0));
            constexpr int piece = 4096, places = 512;
            std::vector<float> b ((size_t) piece);
            const auto count = juce::jmin ((juce::int64) places, (x.length + piece - 1) / piece);
            for (juce::int64 i = 0; i < count; ++i)
            {
                if (keepGoing && (i & 15) == 0 && ! keepGoing()) return false;
                const auto at = count <= 1 || x.length <= (juce::int64) piece * places ? i * piece : (juce::int64) ((double) (x.length - piece) * (double) i / (double) (count - 1));
                const int n = (int) juce::jmin ((juce::int64) piece, x.length - at);
                if (n <= 0) continue;
                x.read (at, n, b.data());
                for (int k = 0; k < n; ++k) { juce::uint32 v; std::memcpy (&v, &b[(size_t) k], 4); mix (v); }
            }
            mark = juce::String::toHexString ((juce::int64) h).paddedLeft ('0', 16) + "-" + juce::String (detectorVersion);
            return true;
        }

        juce::File fileOf (const juce::String& mark) const { return folder.getChildFile (mark + ".tknotes"); }

        bool save (const juce::String& mark, const Detected& d, const std::vector<Note>& notes) const
        {
            if (! folder.createDirectory()) return false;
            juce::TemporaryFile t (fileOf (mark));
            {
                juce::FileOutputStream o (t.getFile(), 1 << 20);
                if (! o.openedOk()) return false;
                const auto& a = d.analysis;
                o.writeInt (magic); o.writeInt (layout); o.writeInt (detectorVersion);
                o.writeDouble (a.sampleRate); o.writeInt64 (a.numSamples); o.writeInt (a.hop); o.writeInt (a.window);
                o.writeInt ((int) a.frames.size()); o.writeInt ((int) d.attacks.size()); o.writeInt ((int) d.spans.size()); o.writeInt ((int) notes.size());
                for (auto& f : a.frames) { o.writeFloat (f.midi); o.writeFloat (f.confidence); o.writeFloat (f.levelDb); o.writeFloat (f.fineDb); }
                for (auto& k : d.attacks) { o.writeDouble (k.time); o.writeFloat (k.strength); }
                for (auto& s : d.spans) { o.writeByte ((char) s.kind); o.writeDouble (s.start); o.writeDouble (s.end); }
                for (auto& n : notes) { o.writeDouble (n.start); o.writeDouble (n.end); o.writeDouble (n.centre); o.writeInt (n.firstFrame); o.writeInt (n.lastFrame); }
                o.writeInt (magic);                                                  // (all of it is there)
                o.flush();
                if (o.getStatus().failed()) return false;
            }
            if (! t.overwriteTargetFileWithTemporary()) return false;
            tidy (fileOf (mark));
            return true;
        }

        bool load (const juce::String& mark, Detected& d, std::vector<Note>& notes) const
        {
            const auto file = fileOf (mark);
            juce::MemoryBlock all;
            if (! file.existsAsFile() || ! file.loadFileAsData (all)) return false;
            juce::MemoryInputStream in (all, false);
            if (in.readInt() != magic || in.readInt() != layout || in.readInt() != detectorVersion) return false;
            Detected r; std::vector<Note> ns;
            auto& a = r.analysis;
            a.fine = true;
            a.sampleRate = in.readDouble(); a.numSamples = in.readInt64(); a.hop = in.readInt(); a.window = in.readInt();
            const int f = in.readInt(), k = in.readInt(), s = in.readInt(), n = in.readInt();
            // (a file that was cut short, or is not one of these, says other numbers than its length)
            if (f < 0 || k < 0 || s < 0 || n < 0 || a.sampleRate <= 0 || a.hop <= 0 || in.getPosition() + 16ll * f + 12ll * k + 17ll * s + 32ll * n + 4 != in.getTotalLength()) return false;
            a.frames.resize ((size_t) f); r.attacks.resize ((size_t) k); r.spans.resize ((size_t) s); ns.resize ((size_t) n);
            for (auto& v : a.frames) { v.midi = in.readFloat(); v.confidence = in.readFloat(); v.levelDb = in.readFloat(); v.fineDb = in.readFloat(); }
            for (auto& v : r.attacks) { v.time = in.readDouble(); v.strength = in.readFloat(); }
            for (auto& v : r.spans) { v.kind = (Span::Kind) juce::jlimit (0, 4, (int) in.readByte()); v.start = in.readDouble(); v.end = in.readDouble(); }
            for (auto& v : ns) { v.start = in.readDouble(); v.end = in.readDouble(); v.centre = in.readDouble(); v.firstFrame = in.readInt(); v.lastFrame = in.readInt(); }
            if (in.readInt() != magic) return false;
            file.setLastAccessTime (juce::Time::getCurrentTime());
            d = std::move (r); notes = std::move (ns);
            return true;
        }

        /** The voices of a chord, in a file of their own beside it. */
        juce::File voicesOf (const juce::String& mark) const { return folder.getChildFile (mark + ".tkvoices"); }

        bool saveVoices (const juce::String& mark, const Voices& v) const
        {
            if (! folder.createDirectory()) return false;
            juce::TemporaryFile t (voicesOf (mark));
            {
                juce::FileOutputStream o (t.getFile(), 1 << 20);
                if (! o.openedOk()) return false;
                const auto& a = v.found;
                o.writeInt (magic + 1); o.writeInt (layout); o.writeInt (voicesVersion);
                o.writeDouble (a.fs); o.writeInt64 (v.lines.numSamples); o.writeInt (a.frames); o.writeInt ((int) a.notes.size());
                for (auto& n : a.notes)
                {
                    o.writeDouble (n.start); o.writeDouble (n.end); o.writeInt (n.pitch); o.writeInt (n.velocity); o.writeInt (n.firstFrame); o.writeInt ((int) n.f0.size());
                    for (auto f : n.f0) o.writeFloat (f);
                    for (auto& h : n.amp) for (auto x : h) o.writeFloat (x);
                }
                o.writeInt (magic + 1);
                o.flush();
                if (o.getStatus().failed()) return false;
            }
            if (! t.overwriteTargetFileWithTemporary()) return false;
            tidy (voicesOf (mark));
            return true;
        }

        bool loadVoices (const juce::String& mark, Voices& v) const
        {
            const auto file = voicesOf (mark);
            juce::MemoryBlock all;
            if (! file.existsAsFile() || ! file.loadFileAsData (all)) return false;
            juce::MemoryInputStream in (all, false);
            if (in.readInt() != magic + 1 || in.readInt() != layout || in.readInt() != voicesVersion) return false;
            Voices r;
            auto& a = r.found;
            a.fs = in.readDouble();
            const auto length = in.readInt64();
            a.frames = in.readInt();
            const int many = in.readInt();
            if (a.fs <= 0 || length < 0 || a.frames < 0 || many < 0) return false;
            a.size = poly::Frames::at (a.fs);
            for (int i = 0; i < many; ++i)
            {
                poly::PolyNote n;
                n.start = in.readDouble(); n.end = in.readDouble(); n.pitch = in.readInt(); n.velocity = in.readInt(); n.firstFrame = in.readInt();
                const int f = in.readInt();
                if (f <= 0 || n.firstFrame < 0 || (juce::int64) f * 4 * (1 + poly::maxHarm) > in.getNumBytesRemaining()) return false;
                std::vector<float> f0 ((size_t) f);
                std::vector<std::array<float, poly::maxHarm>> amp ((size_t) f);
                for (auto& x : f0) x = in.readFloat();
                for (auto& h : amp) for (auto& x : h) x = in.readFloat();
                n.f0 = std::move (f0); n.amp = std::move (amp);
                a.notes.push_back (std::move (n));
            }
            if (in.readInt() != magic + 1) return false;
            file.setLastAccessTime (juce::Time::getCurrentTime());
            layOut (r, length);
            v = std::move (r);
            return true;
        }

        /** Keeps the folder under its size: those not opened for longest go. */
        void tidy (const juce::File& keep) const
        {
            auto files = folder.findChildFiles (juce::File::findFiles, false, "*.tknotes;*.tkvoices");
            juce::int64 sum = 0;
            for (auto& f : files) sum += f.getSize();
            if (sum <= most) return;
            std::sort (files.begin(), files.end(), [] (const juce::File& x, const juce::File& y) { return x.getLastAccessTime() < y.getLastAccessTime(); });
            for (auto& f : files) { if (sum <= most) break; if (f == keep) continue; const auto n = f.getSize(); if (f.deleteFile()) sum -= n; }
        }

    private:
        static constexpr int magic = 0x544b4e41, layout = 1;
        juce::File folder;
        juce::int64 most;
    };
}
