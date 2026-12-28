#pragma once
// The kept versions of a session: "<name> <date> <time>.tki", in one folder with those of every other session beside
// it. A session's own are those named exactly so. (They were once found by the start of the name, so "Song" took the
// backups of "Song Mix" for its own, and tidied them away.)

#include <JuceHeader.h>

namespace tonkori::backupnames
{
    inline juce::String stamp (juce::Time t) { return t.formatted ("%Y-%m-%d %H-%M-%S"); }

    struct Kept
    {
        juce::File file;
        juce::int64 saved = 0;      // when that version was written, to the second
        juce::String stamp;         // when it was kept
        int number = 1;             // a second one kept in the same second is " (2)"
    };

    /** The version a file holds, when it is one of this session's. */
    inline std::optional<Kept> read (const juce::File& f, const juce::String& session)
    {
        const auto name = f.getFileNameWithoutExtension();
        const bool same = juce::File::areFileNamesCaseSensitive() ? name.startsWith (session + " ") : name.startsWithIgnoreCase (session + " ");
        if (! same) return {};
        auto rest = name.substring (session.length() + 1);
        static const juce::String shape ("0000-00-00 00-00-00");
        if (rest.length() < shape.length()) return {};
        for (int i = 0; i < shape.length(); ++i)
            if (shape[i] == '0' ? ! juce::CharacterFunctions::isDigit (rest[i]) : rest[i] != shape[i]) return {};
        Kept k { f, 0, rest.substring (0, shape.length()), 1 };
        rest = rest.substring (shape.length());
        if (rest.isNotEmpty())
        {
            const auto digits = rest.startsWith (" (") && rest.endsWith (")") ? rest.substring (2, rest.length() - 1) : juce::String();
            if (digits.isEmpty() || ! digits.containsOnly ("0123456789")) return {};
            k.number = digits.getIntValue();
        }
        return k;
    }

    /** This session's versions in a folder, the newest first. */
    inline juce::Array<juce::File> list (const juce::File& folder, const juce::String& session, const juce::String& extension)
    {
        std::vector<Kept> kept;
        for (auto& f : folder.findChildFiles (juce::File::findFiles, false, "*" + extension))
            if (auto k = read (f, session))
            {
                k->saved = f.getLastModificationTime().toMilliseconds();
                kept.push_back (std::move (*k));
            }
        std::sort (kept.begin(), kept.end(), [] (const Kept& a, const Kept& b)
        {
            if (a.saved != b.saved) return a.saved > b.saved;
            if (a.stamp != b.stamp) return a.stamp > b.stamp;
            return a.number > b.number;
        });
        juce::Array<juce::File> files;
        for (auto& k : kept) files.add (k.file);
        return files;
    }

    /** Where to keep a version now: never the name of one kept already. */
    inline juce::File next (const juce::File& folder, const juce::String& session, const juce::String& extension)
    {
        const auto name = session + " " + stamp (juce::Time::getCurrentTime());
        auto f = folder.getChildFile (name + extension);
        for (int n = 2; f.exists(); ++n) f = folder.getChildFile (name + " (" + juce::String (n) + ")" + extension);
        return f;
    }
}
