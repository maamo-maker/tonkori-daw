// Included by EngineSelfTest.cpp: group 212 (Branch 1, item 9, Phase 3: Claude where you work; docs/PLAN-CLAUDE-IN-DAW.md,
// section 3, with the owner's answer of 14 Dec: conversations are kept with each session). Written before the code:
//   - the conversation is kept beside the session (Song.assistant.json beside Song.tki), read back when the Assistant
//     opens, carried to the new file by Save As, and never holds the key
//   - Ask Claude about a track, a clip, a plug-in or the selection: the question says what it is about, by the numbers
//     the tools use, so Claude reads that first

#include "ai/AiCore.h"
#include "ai/AiDawTools.h"

namespace aiwhere
{
    namespace ai = tonkori::ai;

    inline juce::var at (const juce::var& v, int i)
    {
        if (auto* a = v.getArray()) if (juce::isPositiveAndBelow (i, a->size())) return a->getReference (i);
        return {};
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        // ===== the conversation, kept beside the session
        {
            const auto session = dir.getChildFile ("Kept Song.tki");
            const auto kept = ai::conversationFileFor (session);
            check (kept.getFileName() == "Kept Song.assistant.json" && kept.getParentDirectory() == session.getParentDirectory(),
                   "Kept conversation: beside the session, named after it (" + kept.getFileName() + ")");

            // a real exchange through the scripted Claude: what it leaves is kept, and read back the same
            ai::Settings settings; settings.mode = ai::Mode::advise;
            juce::Array<juce::var> history;
            {
                ai::Conversation::Host h;
                h.settings = [&] { return settings; };
                h.apiKey = [] { return juce::String ("sk-secret-KEY-987"); };
                h.cancelled = [] { return false; };
                auto transport = [] (const ai::Request&, const std::function<bool()>&)
                {
                    ai::Response r; r.status = 200;
                    r.body = "{\"id\":\"m\",\"type\":\"message\",\"role\":\"assistant\",\"content\":[{\"type\":\"text\",\"text\":\"Three tracks.\"}],\"stop_reason\":\"end_turn\",\"usage\":{\"input_tokens\":3,\"output_tokens\":2}}";
                    return r;
                };
                ai::Conversation c ({}, transport, h);
                c.ask ("How many tracks?");
                const auto h1 = c.history();
                if (auto* a = h1.getArray()) history = *a;
                kept.deleteFile();
                ai::writeConversation (kept, h1, settings.model);

                ai::Conversation again ({}, transport, h);
                again.setHistory (ai::readConversation (kept));
                const auto h2 = again.history();
                const auto text = kept.loadFileAsString();
                check (history.size() == 2 && juce::JSON::toString (h2) == juce::JSON::toString (h1) && again.numMessages() == 2,
                       "Kept conversation: written beside the session and read back the same (" + juce::String (history.size()) + " messages)");
                check (! text.contains ("sk-secret") && ! text.containsIgnoreCase ("authorization") && text.contains ("How many tracks?") && text.contains ("Three tracks."),
                       "Kept conversation: it holds the words and never the key");
                again.ask ("And now?");
                check (again.numMessages() == 4, "Kept conversation: a conversation read back goes on from where it was (4 messages)");
            }

            // Save As carries it to the new file's name, and leaves the old one where it was
            const auto other = dir.getChildFile ("Other Folder").getChildFile ("Copy Song.tki");
            other.getParentDirectory().createDirectory();
            ai::conversationFileFor (other).deleteFile();
            ai::carryConversation (session, other);
            check (ai::conversationFileFor (other).existsAsFile() && kept.existsAsFile()
                       && ai::readConversation (ai::conversationFileFor (other)).size() == 2,
                   "Kept conversation: Save As carries it to the new session's name, and the old session keeps its own");

            // an empty or broken file is no conversation, not a crash
            const auto broken = dir.getChildFile ("Broken.assistant.json");
            broken.replaceWithText ("{ not json");
            check (ai::readConversation (broken).size() == 0 && ai::readConversation (dir.getChildFile ("None.assistant.json")).size() == 0,
                   "Kept conversation: a missing or broken file reads as no conversation");

            // the setting: kept unless turned off (the owner, 14 Dec)
            check (ai::Settings().keepWithSession, "Kept conversation: on unless turned off (the owner's answer, 14 Dec)");
            juce::PropertiesFile::Options opt;
            opt.applicationName = "ai-where-test"; opt.filenameSuffix = "settings"; opt.folderName = dir.getFullPathName();
            juce::PropertiesFile p (dir.getChildFile ("ai-where.settings"), opt);
            p.clear();
            auto s = ai::loadSettings (p);
            s.keepWithSession = false;
            ai::saveSettings (p, s);
            check (! ai::loadSettings (p).keepWithSession, "Kept conversation: the setting is kept");
        }

        // ===== Ask Claude about this: what the question is about, by the numbers the tools use
        {
            auto edit = te::createEmptyEdit (engine, dir.getChildFile ("ai-where.tki"));
            edit->ensureNumberOfAudioTracks (2);
            auto tracks = te::getAudioTracks (*edit);
            tracks[1]->setName ("Vox");
            auto mc = tracks[1]->insertMIDIClip ("Hook", { te::TimePosition::fromSeconds (2.0), te::TimePosition::fromSeconds (6.0) }, nullptr);
            auto first = tracks[1]->insertMIDIClip ("Intro", { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, nullptr);
            juce::ignoreUnused (first);
            auto tools = ai::dawTools ([&] { return edit.get(); });
            juce::String e;
            for (auto& t : tools) if (t.name == "add_insert") t.run (juce::JSON::parse ("{\"track\":2,\"processor\":\"Compressor\"}"), e);
            auto* plug = ai::daw::inserts (tracks[1]->pluginList).getFirst();

            const auto track = ai::daw::aboutTrack (*edit, *tracks[1]);
            const auto clip = mc != nullptr ? ai::daw::aboutClip (*edit, *mc) : juce::String();
            const auto plugin = plug != nullptr ? ai::daw::aboutPlugin (*edit, *plug) : juce::String();
            const auto master = ai::daw::aboutTrack (*edit, *edit->getMasterTrack());
            const auto range = ai::daw::aboutRange ({ te::TimePosition::fromSeconds (1.5), te::TimePosition::fromSeconds (4.25) });
            check (track == "track 2, \"Vox\"" && clip == "clip 2 on track 2, \"Hook\", 2.00 to 6.00 s" && plugin == "Compressor, insert 1 on track 2 (\"Vox\")"
                       && master == "the master" && range == "the selection from 1.50 to 4.25 s",
                   "Ask Claude about this: a track, a clip, a plug-in, the master and the selection are named by the numbers the tools use ("
                   + track + "; " + clip + "; " + plugin + "; " + master + "; " + range + ")");

            const auto q = ai::aboutQuestion (track, "Is it too loud?");
            check (q == "(About track 2, \"Vox\") Is it too loud?" && ai::aboutQuestion ({}, "Hi") == "Hi"
                       && juce::String (ai::systemPrompt()).contains ("(About"),
                   "Ask Claude about this: the question says what it is about, and Claude is told to read that first (" + q + ")");
        }
    }
}
