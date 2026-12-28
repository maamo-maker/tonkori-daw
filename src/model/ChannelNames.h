#pragma once
// Which speaker each channel of a sound file is ("L", "LFE", "Ls"), written into it and read back, and how the channels
// go onto tracks of their own: the front pair in stereo and the rest in mono, or every one in mono.

#include <JuceHeader.h>
#include "../rec/FieldRecorder.h"
#include "StemPoly.h"

namespace tonkori::channelnames
{
    /** A name's speaker bit in a WAV's format chunk, 0 when it has none. */
    inline juce::uint32 bitOf (const juce::String& name)
    {
        static const std::pair<const char*, juce::uint32> bits[] { { "L", 0x1 }, { "R", 0x2 }, { "C", 0x4 }, { "LFE", 0x8 }, { "Ls", 0x10 }, { "Rs", 0x20 }, { "Lrs", 0x10 }, { "Rrs", 0x20 },
                                                                   { "Lc", 0x40 }, { "Rc", 0x80 }, { "Cs", 0x100 }, { "Lss", 0x200 }, { "Rss", 0x400 }, { "Tc", 0x800 }, { "Ltf", 0x1000 },
                                                                   { "Tfc", 0x2000 }, { "Rtf", 0x4000 }, { "Ltr", 0x8000 }, { "Tbc", 0x10000 }, { "Rtr", 0x20000 } };
        for (auto& b : bits) if (name == b.first) return b.second;
        return 0;
    }

    /** The speaker mask for channels in this order: a reader puts channel k on the k-th bit set, so 0 (no speakers
        given) where one has no bit or they stand in another order. */
    inline juce::uint32 maskOf (const juce::StringArray& names)
    {
        juce::uint32 mask = 0, last = 0;
        for (auto& n : names)
        {
            const auto b = bitOf (n);
            if (b == 0 || b <= last) return 0;
            mask |= b;
            last = b;
        }
        return mask;
    }

    /** Writes what each channel is into a finished WAV of any size: its names (iXML's track list) and the format
        chunk's speaker mask. Without names the mask is cleared, so the file claims no speakers it does not know.
        Nothing is read or copied: a film's sound can be larger than the memory. */
    inline bool write (const juce::File& wav, const juce::StringArray& names, bool known)
    {
        juce::int64 maskAt = -1;
        bool rf64 = false;
        {
            juce::FileInputStream in (wav);
            char id[4] {};
            if (! in.openedOk() || in.read (id, 4) != 4) return false;
            rf64 = juce::String (id, 4) == "RF64";
            if (! rf64 && juce::String (id, 4) != "RIFF") return false;
            in.setPosition (12);
            for (bool first = true; in.read (id, 4) == 4; first = false)
            {
                const auto size = (juce::uint32) in.readInt();
                const auto at = in.getPosition();
                if (first && rf64 && juce::String (id, 4) != "ds64") return false;
                if (juce::String (id, 4) == "data") break;
                if (juce::String (id, 4) == "fmt ")
                {
                    if (size >= 40 && (juce::uint16) in.readShort() == 0xfffe) maskAt = at + 20;
                    break;
                }
                if (! in.setPosition (at + (juce::int64) size + (size & 1))) break;
            }
        }
        const auto doc = known ? stempoly::ixml (names) : juce::String();
        const auto bytes = known ? doc.getNumBytesAsUTF8() : (size_t) 0;
        const auto was = wav.getSize();
        const bool fits = rf64 || was + (juce::int64) bytes + 16 < 0xffffffffLL;
        juce::FileOutputStream out (wav);
        if (! out.openedOk()) return false;
        if (maskAt > 0 && names.size() > 2)
        {
            out.setPosition (maskAt);
            out.writeInt ((int) (known ? maskOf (names) : 0u));
        }
        if (known && fits)
        {
            out.setPosition (was);
            if (was % 2 != 0) out.writeByte (0);
            out.write ("iXML", 4);
            out.writeInt ((int) bytes);
            out.write (doc.toRawUTF8(), bytes);
            if (bytes % 2 != 0) out.writeByte (0);
            const auto total = out.getPosition();
            out.setPosition (rf64 ? 20 : 4);
            if (rf64) out.writeInt64 (total - 8); else out.writeInt ((int) (juce::uint32) (total - 8));
        }
        out.flush();
        return out.getStatus().wasOk() && fits;
    }

    /** The names of a WAV's speaker bits, in the order its channels stand. */
    inline juce::StringArray fromMask (juce::uint32 mask)
    {
        const bool sidesAndRears = (mask & 0x30) != 0 && (mask & 0x600) != 0;
        static const char* names[] { "L", "R", "C", "LFE", "Ls", "Rs", "Lc", "Rc", "Cs", "Ls", "Rs", "Tc", "Ltf", "Tfc", "Rtf", "Ltr", "Tbc", "Rtr" };
        juce::StringArray r;
        for (int b = 0; b < 18; ++b)
            if ((mask >> b) & 1)
                r.add (! sidesAndRears ? names[b] : b == 4 ? "Lrs" : b == 5 ? "Rrs" : b == 9 ? "Lss" : b == 10 ? "Rss" : names[b]);
        return r;
    }

    /** Each channel's name: what the file says, else left and right for two, else the channels' numbers. One channel
        alone needs none. */
    inline juce::StringArray of (const juce::File& file, int channels)
    {
        juce::StringArray names;
        rec::field::Recording r;
        if (channels > 1 && rec::field::read (file, r) && r.channels == channels)
        {
            bool all = true;
            for (int c = 0; c < channels; ++c) all = all && c < r.channelNames.size() && r.channelNames[c].isNotEmpty();
            if (all) names = r.channelNames;
            else if (auto m = fromMask (r.speakerMask); m.size() == channels) names = m;
        }
        if (names.size() != channels)
        {
            names.clear();
            for (int c = 0; c < channels; ++c)
                names.add (channels == 1 ? juce::String() : channels == 2 ? juce::String (c == 0 ? "L" : "R") : juce::String (c + 1));
        }
        return names;
    }

    //==============================================================================
    enum class Split { frontPair, allMono };

    /** What goes onto one track: a channel, or the front pair. */
    struct Part
    {
        juce::String name;              // "C", or "L R"
        std::vector<int> channels;      // of the file
        float pan = 0.0f;               // where it is heard from on a stereo output
    };

    /** Left, right or the middle, by the speaker's name (the recorder's own names stay in the middle). */
    inline float panOf (const juce::String& name)
    {
        static const juce::StringArray left { "L", "Ls", "Lss", "Lrs", "Lc", "Lw", "Ltf", "Ltm", "Ltr", "Bfl" }, right { "R", "Rs", "Rss", "Rrs", "Rc", "Rw", "Rtf", "Rtm", "Rtr", "Bfr" };
        return left.contains (name) ? -1.0f : right.contains (name) ? 1.0f : 0.0f;
    }

    inline std::vector<Part> parts (const juce::StringArray& names, const std::vector<int>& channels, Split how)
    {
        std::vector<Part> r;
        int l = -1, rt = -1;
        if (how == Split::frontPair)
            for (int c : channels) { if (names[c] == "L" && l < 0) l = c; if (names[c] == "R" && rt < 0) rt = c; }
        const bool pair = l >= 0 && rt == l + 1;
        for (int c : channels)
        {
            if (pair && c == rt) continue;
            if (pair && c == l) r.push_back ({ "L R", { l, rt }, 0.0f });
            else r.push_back ({ names[c], { c }, panOf (names[c]) });
        }
        return r;
    }

    inline std::vector<Part> parts (const juce::StringArray& names, Split how)
    {
        std::vector<int> all;
        for (int c = 0; c < names.size(); ++c) all.push_back (c);
        return parts (names, all, how);
    }

    /** "L R, C, LFE, Ls, Rs" */
    inline juce::String describe (const std::vector<Part>& p)
    {
        juce::StringArray s;
        for (auto& x : p) s.add (x.name);
        return s.joinIntoString (", ");
    }
}
