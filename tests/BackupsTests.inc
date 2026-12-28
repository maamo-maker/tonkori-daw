// Included by EngineSelfTest.cpp. Group 239: a session's backups and autosaves are its own.

#include "../src/model/SessionFiles.h"
#include "../src/safety/Safety.h"

namespace backupstest
{
    // Backups and autosaves of every session in a folder sit together, named after their session. They used to be
    // found by the start of the name: "Song" listed the backups of "Song Mix" as its own, went back to them, and
    // deleted them once there were more than it keeps. A session's autosave counted as one of its backups too.
    inline void tests (const juce::File& root)
    {
        namespace ss = tonkori::session;
        const auto dir = root.getChildFile ("backups by session");
        dir.deleteRecursively();
        dir.createDirectory();
        const auto song = dir.getChildFile ("Song.tki"), mix = dir.getChildFile ("Song Mix.tki"), dated = dir.getChildFile ("Song 2026-01-02 03-04-05.tki");
        const auto now = juce::Time::getCurrentTime();

        // a kept version of a session, saved this many minutes ago
        auto keepVersion = [&] (const juce::File& folder, const juce::File& session, int minutesAgo)
        {
            const auto when = now - juce::RelativeTime::minutes (minutesAgo);
            auto f = folder.getChildFile (session.getFileNameWithoutExtension() + " " + when.formatted ("%Y-%m-%d %H-%M-%S") + ".tki");
            f.create();
            f.replaceWithText (session.getFileNameWithoutExtension());
            f.setLastModificationTime (when);
            return f;
        };
        auto strangers = [] (const juce::Array<juce::File>& list, const juce::String& own)
        {
            int n = 0;
            for (auto& f : list) if (f.loadFileAsString() != own) ++n;
            return n;
        };

        song.replaceWithText ("Song");
        mix.replaceWithText ("Song Mix");
        dated.replaceWithText (dated.getFileNameWithoutExtension());
        const auto folder = ss::backupFolder (song);
        for (int i = 0; i < 25; ++i) keepVersion (folder, mix, 1000 + i);         // the older ones: the first to go
        for (int i = 0; i < 25; ++i) keepVersion (folder, song, 10 + i);
        for (int i = 0; i < 3; ++i) keepVersion (folder, dated, 5 + i);

        check (ss::backups (song).size() == 25 && strangers (ss::backups (song), "Song") == 0,
               "Backups: \"Song\" lists its own 25, none of \"Song Mix\" or of a session named with a date (" + juce::String (ss::backups (song).size())
               + " listed, " + juce::String (strangers (ss::backups (song), "Song")) + " of another session)");
        check (ss::backups (mix).size() == 25 && ss::backups (dated).size() == 3, "Backups: the sessions with the longer names list theirs ("
               + juce::String (ss::backups (mix).size()) + " of 25, " + juce::String (ss::backups (dated).size()) + " of 3)");

        // the autosave is no backup: it is not listed as one, and not deleted as one
        const auto autosave = tonkori::safety::autosaveFor (song);
        autosave.replaceWithText ("autosave");
        check (! ss::backups (song).contains (autosave), "Backups: a session's autosave is not listed as one of its backups");
        autosave.setLastModificationTime (now - juce::RelativeTime::days (3));

        // saving "Song" keeps 30 of its own, and touches nobody else's
        for (int i = 0; i < 12; ++i) keepVersion (folder, song, 100 + i);
        ss::backupBeforeSave (song);
        check (ss::backups (mix).size() == 25 && ss::backups (dated).size() == 3, "Backups: saving \"Song\" deletes none of the others' ("
               + juce::String (ss::backups (mix).size()) + " of \"Song Mix\"'s 25 left)");
        check (ss::backups (song).size() == 30 && strangers (ss::backups (song), "Song") == 0, "Backups: \"Song\" keeps its last 30 (" + juce::String (ss::backups (song).size()) + ")");
        check (autosave.existsAsFile(), "Backups: saving never deletes the autosave, however old");

        // two saves within a second keep two versions
        {
            const auto quick = dir.getChildFile ("Quick.tki");
            juce::StringArray kept;
            for (int go = 0; go < 5 && kept.size() < 3; ++go)         // (three within one second, whenever the second turns)
            {
                for (auto& f : ss::backups (quick)) f.deleteFile();
                juce::Thread::sleep (1010 - (int) (juce::Time::currentTimeMillis() % 1000));
                const auto second = juce::Time::currentTimeMillis() / 1000;
                for (auto* version : { "one", "two", "three" }) { quick.replaceWithText (version); ss::backupBeforeSave (quick); }
                kept.clear();
                for (auto& f : ss::backups (quick)) kept.add (f.loadFileAsString());
                if (juce::Time::currentTimeMillis() / 1000 == second) break;
            }
            check (kept.joinIntoString (", ") == "three, two, one", "Backups: three saves within a second keep three versions, the newest first (" + kept.joinIntoString (", ") + ")");
        }

        // the rolling autosaves, found the same way
        const auto rolling = tonkori::safety::autosavesFolder (song);
        for (int i = 0; i < 4; ++i) keepVersion (rolling, mix, 1 + i);
        for (int i = 0; i < 2; ++i) keepVersion (rolling, song, 20 + i);
        check (tonkori::safety::rollingAutosaves (song).size() == 2 && strangers (tonkori::safety::rollingAutosaves (song), "Song") == 0
               && tonkori::safety::rollingAutosaves (mix).size() == 4,
               "Autosaves: each session lists its own (" + juce::String (tonkori::safety::rollingAutosaves (song).size()) + " of 2, "
               + juce::String (tonkori::safety::rollingAutosaves (mix).size()) + " of 4)");

        // a session kept in the older format finds its backups too
        {
            const auto old = dir.getChildFile ("Old.tracktionedit");
            old.replaceWithText ("Old");
            ss::backupBeforeSave (old);
            check (ss::backups (old).size() == 1, "Backups: a session in the older format lists its own");
        }
        dir.deleteRecursively();
    }
}
