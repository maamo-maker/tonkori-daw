#pragma once

#include <JuceHeader.h>

/*  A track's name from a file's name: "KICK_IN_take03.wav" is "Kick In", "gtr2_amp.aif" is
    "Guitar 2 Amp", "BV_harmony-L.wav" is "Backing Vocal L". Whole words only, so "ambient"
    is not "Amp" and "hatch" is not "Hi-Hat". Nothing recognised: the caller asks. */

namespace tonkori::names
{
    struct Found { juce::String name; int colour = 8; };        // colour: a slot in the track palette, by family

    namespace detail
    {
        struct Entry { const char* words; const char* name; int colour; };    // words: one form per entry, '+' joins a two-word form

        // families, as the templates color them: strings 0, bass 1, guitars 2, rooms and effects 3, drums 4, keys 5, synths and design 6, voices 7, other 8, click 9
        inline const std::vector<Entry>& table()
        {
            static const std::vector<Entry> t {
                // drums (two-word forms first)
                { "bass+drum", "Kick", 4 }, { "kick", "Kick", 4 }, { "kik", "Kick", 4 }, { "bd", "Kick", 4 },
                { "snare", "Snare", 4 }, { "snr", "Snare", 4 }, { "sn", "Snare", 4 }, { "sd", "Snare", 4 },
                { "hi+hat", "Hi-Hat", 4 }, { "hihat", "Hi-Hat", 4 }, { "hat", "Hi-Hat", 4 }, { "hats", "Hi-Hat", 4 }, { "hh", "Hi-Hat", 4 },
                { "floor+tom", "Floor Tom", 4 }, { "ftom", "Floor Tom", 4 }, { "rack+tom", "Tom", 4 }, { "tom", "Tom", 4 }, { "toms", "Toms", 4 },
                { "overheads", "Overheads", 4 }, { "overhead", "Overhead", 4 }, { "oh", "Overhead", 4 }, { "ohs", "Overheads", 4 },
                { "ride", "Ride", 4 }, { "crash", "Crash", 4 }, { "cymbal", "Cymbal", 4 }, { "cymbals", "Cymbals", 4 },
                { "drums", "Drums", 4 }, { "drum", "Drums", 4 }, { "kit", "Drums", 4 }, { "loop", "Loop", 4 }, { "breakbeat", "Breakbeat", 4 },
                { "perc", "Percussion", 4 }, { "percussion", "Percussion", 4 }, { "shaker", "Shaker", 4 }, { "tambourine", "Tambourine", 4 }, { "tamb", "Tambourine", 4 },
                { "conga", "Congas", 4 }, { "congas", "Congas", 4 }, { "bongo", "Bongos", 4 }, { "bongos", "Bongos", 4 }, { "clap", "Clap", 4 }, { "claps", "Claps", 4 },
                { "timpani", "Timpani", 4 }, { "timp", "Timpani", 4 }, { "cowbell", "Cowbell", 4 },
                { "room", "Room", 3 }, { "rooms", "Room", 3 }, { "ambience", "Ambience", 3 }, { "amb", "Ambience", 3 }, { "hall", "Hall", 3 },
                // bass
                { "double+bass", "Double Bass", 0 }, { "contrabass", "Double Bass", 0 }, { "upright+bass", "Upright Bass", 1 }, { "synth+bass", "Synth Bass", 6 }, { "sub+bass", "Sub Bass", 6 },
                { "bass", "Bass", 1 }, { "bs", "Bass", 1 }, { "basses", "Basses", 0 }, { "808", "808", 6 },
                // guitars
                { "acoustic+guitar", "Acoustic Guitar", 2 }, { "ac+gtr", "Acoustic Guitar", 2 }, { "acoustic", "Acoustic Guitar", 2 }, { "electric+guitar", "Guitar", 2 },
                { "guitar", "Guitar", 2 }, { "guitars", "Guitars", 2 }, { "gtr", "Guitar", 2 }, { "gtrs", "Guitars", 2 }, { "gt", "Guitar", 2 },
                { "nylon", "Nylon Guitar", 2 }, { "banjo", "Banjo", 2 }, { "mandolin", "Mandolin", 2 }, { "ukulele", "Ukulele", 2 }, { "uke", "Ukulele", 2 }, { "pedal+steel", "Pedal Steel", 2 },
                // keys
                { "piano", "Piano", 5 }, { "pno", "Piano", 5 }, { "pf", "Piano", 5 }, { "grand", "Piano", 5 }, { "upright", "Upright Piano", 5 },
                { "rhodes", "Rhodes", 5 }, { "wurli", "Wurlitzer", 5 }, { "wurlitzer", "Wurlitzer", 5 }, { "ep", "Electric Piano", 5 },
                { "organ", "Organ", 5 }, { "hammond", "Organ", 5 }, { "b3", "Organ", 5 }, { "clav", "Clavinet", 5 }, { "clavinet", "Clavinet", 5 },
                { "keys", "Keys", 5 }, { "keyboard", "Keys", 5 }, { "kbd", "Keys", 5 }, { "harpsichord", "Harpsichord", 5 }, { "celesta", "Celeste", 5 }, { "celeste", "Celeste", 5 },
                { "harp", "Harp", 5 }, { "marimba", "Marimba", 5 }, { "vibes", "Vibraphone", 5 }, { "vibraphone", "Vibraphone", 5 }, { "glock", "Glockenspiel", 5 },
                { "glockenspiel", "Glockenspiel", 5 }, { "xylophone", "Xylophone", 5 }, { "bells", "Bells", 5 }, { "tonkori", "Tonkori", 2 },
                // synths
                { "synth", "Synth", 6 }, { "synths", "Synths", 6 }, { "syn", "Synth", 6 }, { "pad", "Pad", 6 }, { "pads", "Pads", 6 }, { "arp", "Arp", 6 },
                { "pluck", "Pluck", 6 }, { "drone", "Drone", 6 }, { "fx", "Effects", 6 }, { "sfx", "Effects", 6 }, { "riser", "Riser", 6 }, { "whoosh", "Whoosh", 6 },
                { "foley", "Foley", 1 }, { "atmos", "Atmosphere", 3 },
                // voices
                { "lead+vocal", "Lead Vocal", 7 }, { "lead+vox", "Lead Vocal", 7 }, { "lead+vocals", "Lead Vocal", 7 }, { "lv", "Lead Vocal", 7 },
                { "backing+vocal", "Backing Vocal", 7 }, { "backing+vocals", "Backing Vocals", 7 }, { "bv", "Backing Vocal", 7 }, { "bvs", "Backing Vocals", 7 },
                { "bgv", "Backing Vocal", 7 }, { "bgvs", "Backing Vocals", 7 }, { "harmony", "Harmony", 7 }, { "harmonies", "Harmonies", 7 }, { "double", "Double", 7 },
                { "vocal", "Vocal", 7 }, { "vocals", "Vocals", 7 }, { "vox", "Vocal", 7 }, { "vx", "Vocal", 7 }, { "voc", "Vocal", 7 }, { "voice", "Voice", 7 },
                { "choir", "Choir", 7 }, { "adlib", "Ad-lib", 7 }, { "adlibs", "Ad-libs", 7 }, { "rap", "Rap", 7 }, { "spoken", "Spoken Word", 7 },
                { "dialogue", "Dialogue", 7 }, { "dialog", "Dialogue", 7 }, { "dx", "Dialogue", 7 }, { "vo", "Voice-over", 7 }, { "narration", "Narration", 7 },
                { "host", "Host", 7 }, { "guest", "Guest", 7 }, { "interview", "Interview", 7 },
                // strings, brass, winds
                { "violins", "Violins", 0 }, { "violin", "Violin", 0 }, { "vln", "Violin", 0 }, { "vl", "Violin", 0 }, { "violas", "Violas", 0 }, { "viola", "Viola", 0 }, { "vla", "Viola", 0 },
                { "celli", "Celli", 0 }, { "cellos", "Celli", 0 }, { "cello", "Cello", 0 }, { "vc", "Cello", 0 }, { "vlc", "Cello", 0 }, { "strings", "Strings", 0 }, { "str", "Strings", 0 },
                { "french+horn", "Horn", 1 }, { "horns", "Horns", 1 }, { "horn", "Horn", 1 }, { "trumpets", "Trumpets", 1 }, { "trumpet", "Trumpet", 1 }, { "tpt", "Trumpet", 1 },
                { "trombones", "Trombones", 1 }, { "trombone", "Trombone", 1 }, { "tbn", "Trombone", 1 }, { "tuba", "Tuba", 1 }, { "brass", "Brass", 1 },
                { "flutes", "Flutes", 2 }, { "flute", "Flute", 2 }, { "fl", "Flute", 2 }, { "piccolo", "Piccolo", 2 }, { "oboe", "Oboe", 2 }, { "ob", "Oboe", 2 },
                { "clarinet", "Clarinet", 2 }, { "cl", "Clarinet", 2 }, { "bassoon", "Bassoon", 2 }, { "bsn", "Bassoon", 2 }, { "winds", "Woodwinds", 2 }, { "woodwinds", "Woodwinds", 2 },
                { "sax", "Saxophone", 2 }, { "saxophone", "Saxophone", 2 }, { "alto", "Alto Sax", 2 }, { "tenor", "Tenor Sax", 2 }, { "bari", "Baritone Sax", 2 },
                { "harmonica", "Harmonica", 2 }, { "accordion", "Accordion", 5 },
                // orchestra pickups, and the rest
                { "decca", "Tree", 0 }, { "tree", "Tree", 0 }, { "outrigger", "Outrigger", 0 }, { "outriggers", "Outriggers", 0 }, { "spot", "Spot", 0 },
                { "click", "Click", 9 }, { "metronome", "Click", 9 }, { "talkback", "Talkback", 9 }, { "tb", "Talkback", 9 },
                { "ref", "Reference", 8 }, { "reference", "Reference", 8 }, { "mix", "Mix", 8 }, { "master", "Master", 8 }, { "stem", "Stem", 8 },
            };
            return t;
        }

        // words that say which mic or side, kept after the instrument's name
        inline juce::String qualifier (const juce::String& w)
        {
            static const std::map<juce::String, juce::String> q {
                { "in", "In" }, { "out", "Out" }, { "inside", "In" }, { "outside", "Out" }, { "top", "Top" }, { "bottom", "Bottom" }, { "bot", "Bottom" }, { "btm", "Bottom" },
                { "under", "Bottom" }, { "l", "L" }, { "r", "R" }, { "left", "L" }, { "right", "R" }, { "c", "C" }, { "centre", "C" }, { "center", "C" }, { "m", "M" }, { "s", "S" },
                { "di", "DI" }, { "amp", "Amp" }, { "cab", "Amp" }, { "close", "Close" }, { "far", "Far" }, { "near", "Close" }, { "mono", "Mono" }, { "stereo", "Stereo" },
                { "hi", "High" }, { "high", "High" }, { "lo", "Low" }, { "low", "Low" }, { "sub", "Sub" }, { "front", "Front" }, { "back", "Back" }, { "rear", "Rear" },
                { "dry", "Dry" }, { "wet", "Wet" }, { "lead", "Lead" }, { "rhythm", "Rhythm" }, { "solo", "Solo" }, { "ribbon", "Ribbon" }, { "dyn", "Dynamic" },
            };
            auto it = q.find (w);
            return it != q.end() ? it->second : juce::String();
        }

        /** The file name in lower-case words: split at anything not a letter or digit, at a change between
            letters and digits, and where lower case turns to upper case ("KickIn" is kick, in). */
        inline juce::StringArray words (const juce::String& fileName)
        {
            juce::StringArray out;
            juce::String cur;
            auto kind = [] (juce::juce_wchar c) { return juce::CharacterFunctions::isDigit (c) ? 1 : juce::CharacterFunctions::isLetter (c) ? 2 : 0; };
            juce::juce_wchar prev = 0;
            for (auto p = fileName.getCharPointer(); ! p.isEmpty(); ++p)
            {
                const auto c = *p;
                const int k = kind (c);
                const bool split = k == 0 || (prev != 0 && kind (prev) != 0 && kind (prev) != k)                                     // letters to digits, digits to letters
                                   || (k == 2 && kind (prev) == 2 && juce::CharacterFunctions::isUpperCase (c) && juce::CharacterFunctions::isLowerCase (prev));    // camelCase
                if (split && cur.isNotEmpty()) { out.add (cur.toLowerCase()); cur.clear(); }
                if (k != 0) cur << juce::String::charToString (c);
                prev = c;
            }
            if (cur.isNotEmpty()) out.add (cur.toLowerCase());
            // "hi hat 2" and "b3" stay whole: a letter-digit word known to the table is joined back
            for (int i = 0; i + 1 < out.size(); ++i)
                for (auto& e : table())
                    if (juce::String (e.words) == out[i] + out[i + 1]) { out.set (i, out[i] + out[i + 1]); out.remove (i + 1); break; }
            return out;
        }

        // words to leave out of a name made from a file: takes, dates, versions, file noise
        inline bool noise (const juce::String& w)
        {
            static const juce::StringArray n { "take", "tk", "tke", "comp", "edit", "edited", "final", "mixdown", "bounce", "bounced", "print", "rec", "recording", "audio",
                                               "track", "trk", "wav", "aif", "aiff", "v", "ver", "version", "copy", "new", "old", "untitled", "consolidated", "the", "and", "of", "a" };
            return n.contains (w);
        }
    }

    /** The instrument in a file's name, with its mic and side, or nothing. */
    inline std::optional<Found> fromFileName (const juce::String& fileNameWithoutExtension)
    {
        using namespace detail;
        const auto w = words (fileNameWithoutExtension);
        for (int i = 0; i < w.size(); ++i)
        {
            const Entry* hit = nullptr;
            int len = 0;
            for (auto& e : table())
            {
                const juce::StringArray parts = juce::StringArray::fromTokens (e.words, "+", "");
                if (i + parts.size() > w.size()) continue;
                bool all = true;
                for (int k = 0; k < parts.size() && all; ++k) all = w[i + k] == parts[k];
                if (all && parts.size() > len) { hit = &e; len = parts.size(); }
            }
            if (hit == nullptr) continue;

            juce::String name (hit->name);
            juce::StringArray extra;
            int j = i + len;
            // a number right after it (Tom 2, Guitar 1; a padded one, 03, is a take, not an instrument), then mic and side words
            if (j < w.size() && w[j].containsOnly ("0123456789") && ! w[j].startsWith ("0") && w[j].getIntValue() > 0 && w[j].getIntValue() < 100) extra.add (w[j]), ++j;
            for (; j < w.size(); ++j)
            {
                const auto q = qualifier (w[j]);
                if (q.isNotEmpty() && ! extra.contains (q)) extra.add (q);
                else break;
            }
            // and a mic or side word just before it (L Overhead is Overhead L)
            if (i > 0) if (const auto q = qualifier (w[i - 1]); q.isNotEmpty() && q != "Lead" && ! extra.contains (q)) extra.add (q);
            return Found { name + (extra.isEmpty() ? juce::String() : " " + extra.joinIntoString (" ")), hit->colour };
        }
        return std::nullopt;
    }

    /** A plain name from a file's name, for the question when nothing was recognised: words, capitalized, without takes and numbers. */
    inline juce::String plainName (const juce::String& fileNameWithoutExtension)
    {
        juce::StringArray kept;
        for (auto& w : detail::words (fileNameWithoutExtension))
            if (! detail::noise (w) && ! w.containsOnly ("0123456789")) kept.add (w.substring (0, 1).toUpperCase() + w.substring (1));
        auto s = kept.joinIntoString (" ").trim();
        return s.isEmpty() ? fileNameWithoutExtension : s;
    }
}
