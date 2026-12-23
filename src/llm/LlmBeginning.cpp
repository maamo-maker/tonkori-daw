#include "LlmBeginning.h"
#include "../ai/AiCore.h"

namespace tonkori::llm
{
    /** The same request in the form the engine's own template takes: only the beginning, with `words` as a first question. */
    static juce::var asTemplate (const juce::var& body, const juce::String& words)
    {
        juce::Array<juce::var> tools;
        if (auto* list = body["tools"].getArray())
            for (auto& t : *list)
                tools.add (ai::object ({ { "type", "function" }, { "function", ai::object ({ { "name", t["name"] }, { "description", t["description"] }, { "parameters", t["input_schema"] } }) } }));
        auto out = ai::object ({ { "messages", ai::array ({ ai::object ({ { "role", "system" }, { "content", body["system"] } }), ai::object ({ { "role", "user" }, { "content", words } }) }) },
                                 { "chat_template_kwargs", body["chat_template_kwargs"] } });
        if (! tools.isEmpty()) out.getDynamicObject()->setProperty ("tools", juce::var (tools));
        return out;
    }

    juce::File Beginning::fileFor (const Model& m, const juce::var& body) const
    {
        const auto program = service.given().program;                // another build of the engine reads another state
        const auto all = m.sha256 + juce::String (program.getSize()) + "/" + juce::String (program.getLastModificationTime().toMilliseconds()) + juce::JSON::toString (asTemplate (body, {}), true);
        return dir.getChildFile (m.id + "-" + juce::SHA256 (all.toUTF8()).toHexString().substring (0, 24) + ".state");
    }

    Beginning::Done Beginning::prepare (const Model& m, const juce::var& body, const Cancelled& cancelled, const Say& say)
    {
        Done d;
        const auto began = juce::Time::getMillisecondCounterHiRes();
        auto finish = [&] (const juce::String& why = {}) { d.why = why; d.seconds = (juce::Time::getMillisecondCounterHiRes() - began) / 1000.0; service.touch(); return d; };
        const auto socket = service.helper().socketFile();
        ExchangeOptions o;
        o.cancelled = cancelled;
        o.silentMs = 180000;
        auto post = [&] (const juce::String& path, const juce::var& b) { return exchange (socket, "POST", path, juce::JSON::toString (b, true), o); };
        const auto file = fileFor (m, body);

        if (file.existsAsFile())
        {
            const auto x = post ("/slots/0?action=restore", ai::object ({ { "filename", file.getFileName() } }));
            if (x.status == 200) { d.restored = true; d.tokens = (int) juce::JSON::parse (x.text())["n_restored"]; file.setLastModificationTime (juce::Time::getCurrentTime()); return finish(); }
            if (x.cancelled) return finish ("cancelled");
            file.deleteFile();                                       // half written, or damaged: read again, and saved again
        }

        // where the beginning ends: what two different questions have in common, in the engine's own tokens
        juce::Array<juce::var> tokens[2];
        for (int i = 0; i < 2; ++i)
        {
            const auto a = post ("/apply-template", asTemplate (body, i == 0 ? "Alpha, one." : "Zebra: two?"));
            if (a.status != 200) return finish ("the engine would not write it out (HTTP " + juce::String (a.status) + ")");
            const auto t = post ("/tokenize", ai::object ({ { "content", juce::JSON::parse (a.text())["prompt"] }, { "add_special", true }, { "parse_special", true } }));
            const auto list = juce::JSON::parse (t.text())["tokens"];
            if (t.status != 200 || list.getArray() == nullptr) return finish ("the engine would not count it (HTTP " + juce::String (t.status) + ")");
            tokens[i] = *list.getArray();
        }
        int same = 0;
        while (same < tokens[0].size() && same < tokens[1].size() && (int) tokens[0][same] == (int) tokens[1][same]) ++same;
        d.tokens = same;
        if (same < worthSaving) return finish();
        // the question itself goes another way into the engine: if that way writes it out differently, a saved state is of no use
        {
            auto asked = body.clone();
            asked.getDynamicObject()->setProperty ("messages", ai::array ({ ai::object ({ { "role", "user" }, { "content", "Alpha, one." } }) }));
            const auto c = post ("/v1/messages/count_tokens", asked);
            if (c.status != 200 || (int) juce::JSON::parse (c.text())["input_tokens"] != tokens[0].size()) return finish ("the engine writes a question out in two ways");
        }
        if (say) say ("Reading its instructions, this once", -1.0);
        tokens[0].removeRange (same, tokens[0].size() - same);
        const auto read = post ("/completion", ai::object ({ { "prompt", juce::var (tokens[0]) }, { "n_predict", 0 }, { "cache_prompt", true }, { "id_slot", 0 }, { "stream", false } }));
        if (read.status != 200) return finish (read.cancelled ? "cancelled" : "it could not be read beforehand (HTTP " + juce::String (read.status) + ")");
        d.read = true;
        dir.createDirectory();
        // a state is some hundreds of megabytes: two a model are kept, and none on a disk that is nearly full
        std::vector<juce::File> others;
        for (const auto& e : juce::RangedDirectoryIterator (dir, false, m.id + "-*.state", juce::File::findFiles)) if (e.getFile() != file) others.push_back (e.getFile());
        std::sort (others.begin(), others.end(), [] (auto& a, auto& b) { return a.getLastModificationTime() > b.getLastModificationTime(); });
        for (size_t i = 1; i < others.size(); ++i) others[i].deleteFile();
        const auto room = service.given().freeBytes ? service.given().freeBytes (dir) : dir.getBytesFreeOnVolume();
        if (room < 20000000000) return finish ("there is no room on this Mac to save it");
        const auto saved = post ("/slots/0?action=save", ai::object ({ { "filename", file.getFileName() } }));
        d.saved = saved.status == 200 && file.existsAsFile();
        if (! d.saved) file.deleteFile();
        return finish (d.saved ? juce::String() : "it could not be saved (HTTP " + juce::String (saved.status) + ")");
    }
}
