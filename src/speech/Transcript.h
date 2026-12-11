#pragma once

#if __has_include(<JuceHeader.h>)
 #include <JuceHeader.h>
#else
 #include <juce_audio_basics/juce_audio_basics.h>
 #include <juce_data_structures/juce_data_structures.h>
#endif

/*  Speech-to-Text, the part that needs no model: what a transcript is, how it is kept, searched, and
    where a word's edges are cut.

    A transcript belongs to an audio file, not to a clip: its words carry times in the file's own seconds,
    so every clip that plays the file (moved, trimmed, split, copied) shows the right words without being
    transcribed again. Transcripts are kept in the session (TKTRANSCRIPTS), so they travel with it.

    Words come from the recogniser with times good to a few hundredths of a second. Separate Clip by Word
    cuts where the audio is quietest near each boundary (the lowest 10 ms energy within a short window),
    so a cut never lands inside a word's sound. */

namespace tonkori::speech
{
    struct Word
    {
        double start = 0, end = 0;     // seconds in the source file
        juce::String text;             // as heard, with its punctuation ("country.")
        float p = 1.0f;                // the recogniser's confidence, 0..1
    };

    struct Transcript
    {
        juce::String file;             // the audio file's full path
        juce::int64 size = 0, modified = 0;
        juce::String model, language;
        std::vector<Word> words;

        bool matchesFile (const juce::File& f) const
        {
            return f.getFullPathName() == file && f.getSize() == size && f.getLastModificationTime().toMilliseconds() == modified;
        }

        juce::String text() const
        {
            juce::StringArray s;
            for (auto& w : words) s.add (w.text);
            return s.joinIntoString (" ");
        }

        /** The words wholly or partly inside [from, to) of the source. */
        std::vector<int> wordsBetween (double from, double to) const
        {
            std::vector<int> v;
            for (int i = 0; i < (int) words.size(); ++i)
                if (words[(size_t) i].end > from && words[(size_t) i].start < to) v.push_back (i);
            return v;
        }

        static constexpr const char* treeType = "TRANSCRIPT";

        juce::ValueTree toTree() const
        {
            juce::ValueTree t (treeType);
            t.setProperty ("file", file, nullptr);
            t.setProperty ("size", size, nullptr);
            t.setProperty ("modified", modified, nullptr);
            t.setProperty ("model", model, nullptr);
            t.setProperty ("language", language, nullptr);
            juce::String lines;
            for (auto& w : words)
                lines << juce::String (w.start, 3) << '\t' << juce::String (w.end, 3) << '\t' << juce::String (w.p, 3) << '\t'
                      << w.text.replaceCharacters ("\t\r\n", "   ") << '\n';
            t.setProperty ("words", lines, nullptr);
            return t;
        }

        static Transcript fromTree (const juce::ValueTree& t)
        {
            Transcript x;
            x.file = t.getProperty ("file").toString();
            x.size = (juce::int64) t.getProperty ("size", 0);
            x.modified = (juce::int64) t.getProperty ("modified", 0);
            x.model = t.getProperty ("model").toString();
            x.language = t.getProperty ("language").toString();
            for (auto line : juce::StringArray::fromLines (t.getProperty ("words").toString()))
            {
                const auto parts = juce::StringArray::fromTokens (line, "\t", {});
                if (parts.size() < 4) continue;
                Word w;
                w.start = parts[0].getDoubleValue();
                w.end = parts[1].getDoubleValue();
                w.p = parts[2].getFloatValue();
                w.text = parts[3];
                if (w.text.isNotEmpty() && w.end >= w.start) x.words.push_back (w);
            }
            return x;
        }
    };

    //==============================================================================
    /** A word as search sees it: lower case, without accents or punctuation ("Écoute," -> "ecoute"). The same on
        every system (no locale): Latin and Cyrillic capitals are lowered here, letters of other scripts are kept. */
    inline juce::String fold (const juce::String& s)
    {
        static const juce::String from = juce::CharPointer_UTF8 ("\xc3\xa0\xc3\xa1\xc3\xa2\xc3\xa3\xc3\xa4\xc3\xa5\xc3\xa7\xc3\xa8\xc3\xa9\xc3\xaa\xc3\xab\xc3\xac\xc3\xad\xc3\xae\xc3\xaf"
                                                                 "\xc3\xb1\xc3\xb2\xc3\xb3\xc3\xb4\xc3\xb5\xc3\xb6\xc3\xb9\xc3\xba\xc3\xbb\xc3\xbc\xc3\xbd\xc3\xbf\xc5\x93\xc3\xa6\xc3\xb8");
        static const juce::String to = "aaaaaaceeeeiiiinooooouuuuyyoao";
        juce::String out;
        for (auto c : s)
        {
            if (c >= 'A' && c <= 'Z') c += 32;
            else if ((c >= 0xC0 && c <= 0xDE && c != 0xD7) || (c >= 0x410 && c <= 0x42F)) c += 32;        // Latin-1 and Cyrillic capitals
            else if (c == 0x152) c = 0x153;                                                                  // OE
            const int i = from.indexOfChar (c);
            if (i >= 0) c = to[i];
            if (c < 128)
            {
                if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out << juce::String::charToString (c);
            }
            else
            {
                const bool punctuation = (c >= 0x2000 && c <= 0x206F) || (c >= 0x3000 && c <= 0x303F) || (c >= 0xFF00 && c <= 0xFF0F)
                                         || c == 0xA1 || c == 0xAB || c == 0xB7 || c == 0xBB || c == 0xBF;   // ' " -- ... « » ¡ ¿ and CJK marks
                if (! punctuation) out << juce::String::charToString (c);
            }
        }
        return out;
    }

    /** Splits typed text into folded words. */
    inline juce::StringArray foldedWords (const juce::String& text)
    {
        juce::StringArray v;
        for (auto& t : juce::StringArray::fromTokens (text, " \t\r\n-", {}))
            if (const auto f = fold (t); f.isNotEmpty()) v.add (f);
        return v;
    }

    struct Hit
    {
        int first = 0, last = 0;       // word indices, inclusive
        double start = 0, end = 0;     // source seconds
    };

    /** Where a phrase is said: consecutive words equal to the typed words (the last may be the start of a
        word, as one types). Case, accents and punctuation do not count. */
    inline std::vector<Hit> search (const Transcript& t, const juce::String& query)
    {
        std::vector<Hit> hits;
        const auto q = foldedWords (query);
        if (q.isEmpty()) return hits;
        std::vector<juce::String> w;
        for (auto& x : t.words) w.push_back (fold (x.text));
        for (int i = 0; i + q.size() <= (int) w.size(); ++i)
        {
            bool ok = true;
            for (int k = 0; k < q.size() && ok; ++k)
            {
                const auto& word = w[(size_t) (i + k)];
                ok = (k == q.size() - 1) ? word.startsWith (q[k]) : word == q[k];
            }
            if (ok) hits.push_back ({ i, i + q.size() - 1, t.words[(size_t) i].start, t.words[(size_t) (i + q.size() - 1)].end });
        }
        return hits;
    }

    //==============================================================================
    /** 10 ms RMS of a mono signal, every 2.5 ms: where the quiet is. */
    class Energy
    {
    public:
        Energy (const float* x, juce::int64 n, double rate) : sampleRate (rate)
        {
            hop = juce::jmax (1, (int) std::lround (rate * 0.0025));
            const int win = juce::jmax (2, (int) std::lround (rate * 0.010));
            for (juce::int64 c = 0; c < n; c += hop)
            {
                const auto a = juce::jmax ((juce::int64) 0, c - win / 2), b = juce::jmin (n, c + win / 2);
                double s = 0;
                for (auto i = a; i < b; ++i) s += (double) x[i] * x[i];
                rms.push_back ((float) std::sqrt (s / (double) juce::jmax ((juce::int64) 1, b - a)));
            }
        }

        /** The quietest moment between two times (seconds), on the 2.5 ms grid. */
        double quietestBetween (double from, double to) const
        {
            if (rms.empty()) return from;
            const auto a = juce::jlimit (0, (int) rms.size() - 1, (int) std::floor (from * sampleRate / hop));
            const auto b = juce::jlimit (a, (int) rms.size() - 1, (int) std::ceil (to * sampleRate / hop));
            int best = a;
            for (int i = a; i <= b; ++i) if (rms[(size_t) i] < rms[(size_t) best]) best = i;
            return (double) best * hop / sampleRate;
        }

        float levelAt (double t) const
        {
            if (rms.empty()) return 0;
            return rms[(size_t) juce::jlimit (0, (int) rms.size() - 1, (int) std::lround (t * sampleRate / hop))];
        }

    private:
        double sampleRate;
        int hop = 1;
        std::vector<float> rms;
    };

    /** One piece of a clip cut by word: a word, or a pause between words (word = -1). Source seconds. */
    struct Piece
    {
        double start = 0, end = 0;
        int word = -1;
    };

    /** How Separate Clip by Word cuts [from, to) of a source: a piece per word, each edge moved to the
        quietest moment near it; a pause longer than pauseSeconds becomes a piece of its own; what is before
        the first word and after the last is a pause piece. Pieces are in order, touching, and cover [from, to). */
    inline std::vector<Piece> piecesByWord (const Transcript& t, const Energy& e, double from, double to, double pauseSeconds = 0.25)
    {
        std::vector<Piece> out;
        auto idx = t.wordsBetween (from, to);
        // only words wholly inside the range are cut out; one straddling an edge stays in the piece beside it
        idx.erase (std::remove_if (idx.begin(), idx.end(), [&] (int i) { return t.words[(size_t) i].start < from || t.words[(size_t) i].end > to; }), idx.end());
        if (idx.empty()) { out.push_back ({ from, to, -1 }); return out; }

        // 1. each word's own start and end, moved to the quiet near them
        const size_t n = idx.size();
        std::vector<double> s (n), en (n);
        std::vector<bool> pause (n, false);          // a pause piece before word k
        auto W = [&] (size_t k) -> const Word& { return t.words[(size_t) idx[k]]; };
        s[0] = e.quietestBetween (juce::jmax (from, W (0).start - 0.15), juce::jmin (W (0).end, W (0).start + 0.04));
        for (size_t k = 1; k < n; ++k)
        {
            const double gap = W (k).start - W (k - 1).end;
            if (gap > pauseSeconds)
            {
                const double mid = W (k - 1).end + gap * 0.5;
                en[k - 1] = e.quietestBetween (W (k - 1).end, juce::jmin (W (k - 1).end + 0.12, mid));
                s[k] = e.quietestBetween (juce::jmax (W (k).start - 0.15, mid), W (k).start + 0.04);
                pause[k] = true;
            }
            else
            {
                const double lo = juce::jmin (W (k - 1).end, W (k).start) - 0.08, hi = juce::jmax (W (k - 1).end, W (k).start) + 0.08;
                en[k - 1] = s[k] = e.quietestBetween (juce::jmax (lo, W (k - 1).start), juce::jmin (hi, W (k).end));
            }
        }
        en[n - 1] = e.quietestBetween (juce::jmax (W (n - 1).start, W (n - 1).end - 0.04), juce::jmin (to, W (n - 1).end + 0.15));

        // never backwards, never outside the range
        double at = from;
        for (size_t k = 0; k < n; ++k)
        {
            s[k] = juce::jlimit (at, to, s[k]);
            en[k] = juce::jlimit (s[k], to, en[k]);
            at = en[k];
        }

        // 2. the pieces: a pause before the first word, the words, the long pauses, a pause after the last
        if (s[0] > from) out.push_back ({ from, s[0], -1 });
        for (size_t k = 0; k < n; ++k)
        {
            if (k > 0 && pause[k] && s[k] > en[k - 1]) out.push_back ({ en[k - 1], s[k], -1 });
            const double begin = k > 0 && ! pause[k] ? en[k - 1] : s[k];
            out.push_back ({ begin, en[k], idx[k] });
        }
        if (en[n - 1] < to) out.push_back ({ en[n - 1], to, -1 });
        out.erase (std::remove_if (out.begin(), out.end(), [] (const Piece& p) { return p.end - p.start < 1.0e-4; }), out.end());
        return out;
    }
}
