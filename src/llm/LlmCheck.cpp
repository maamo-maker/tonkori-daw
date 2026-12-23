#include "LlmCheck.h"

namespace tonkori::llm
{
    Report checkThisMac (Service& s, const juce::String& build, const Cancelled& cancelled, const Say& say)
    {
        Report r;
        const auto when = juce::Time::getCurrentTime();
        auto d1 = [] (double v) { return juce::String (v, 1); };
        juce::StringArray t { juce::String ("Tonkori LLM: Check This Mac"), when.formatted ("%d %B %Y, %H:%M"), juce::String() };
        t.add ("Tonkori DAW: " + build);
        t.add ("System: " + systemName() + ", " + juce::SystemStats::getCpuModel().trim());
        const auto before = memoryNow();
        t.add ("Memory: " + gigabytes (before.total, 0) + ", " + gigabytes (before.available) + " free before loading (Tonkori and its session hold " + gigabytes (before.session) + ")");

        const auto* quick = findModel ("quick", s.list());
        if (quick != nullptr && ! s.look (*quick).usable()) quick = s.chosen();
        if (quick == nullptr) { r.problem = "There is no model to check."; return r; }

        // from its file, not from what an earlier question left loaded
        s.unload();
        Service::Answering hold (s);
        r.problem = s.waitForTake (cancelled, say) ? s.load (*quick, cancelled, say) : juce::String ("Stopped.");
        if (r.problem == "Stopped.") return r;
        t.add ({});
        t.add (quick->name);
        if (r.problem.isNotEmpty()) t.add ("Not loaded: " + r.problem);
        else
        {
            const auto f = s.engineFacts();
            t.add ("Its file: " + gigabytes (quick->bytes) + ", SHA-256 as expected, read from " + (f.onThisMac ? juce::String ("the copy on this Mac's own disk") : juce::String ("the models' drive")));
            t.add ("That drive: " + f.drive.kindWords() + ", " + f.drive.format + "; read at " + juce::String (juce::roundToInt (f.readMBs)) + " MB/s" + (f.readMBs > 3000.0 ? " (from memory: the system still held it)" : ""));
            t.add ("Ready after " + d1 (f.loadSeconds) + " s");
            t.add ((f.onGpu() ? "The graphics processor did the work: " : f.layersOnGpu > 0 ? "The graphics processor did part of the work: " : "The graphics processor did NOT do the work: ")
                   + juce::String (f.layersOnGpu) + " of " + juce::String (f.layers) + " layers" + (f.device.isNotEmpty() ? " (" + f.device + ")" : juce::String()));

            t.add (juce::String ("Kept from the network by the system's sandbox: ") + (f.sandboxed ? "yes" : "no (it still has no network port, and nothing to download with)"));

            // one question, on a line of its own: no session, no history
            ai::Request rq;
            juce::String words;
            Local::Host h;
            h.status = say;
            h.cancelled = cancelled;
            h.sayPartial = [&words] (const juce::String&, const juce::String& piece, bool) { words << piece; };
            // (it answers from the model just loaded: the one chosen may be another)
            const auto chosen = s.settings().model;
            s.change ([&] (Settings& x) { x.model = quick->id; });
            Local one (std::shared_ptr<Service> (std::shared_ptr<Service>(), &s), {}, h);
            const auto o = one.ask (checkQuestion());
            s.change ([&] (Settings& x) { x.model = chosen; });
            if (o.problem == "Stopped.") { r.problem = o.problem; return r; }
            juce::StringArray counted;
            counted.addTokens (words, " \t\r\n", "");
            counted.removeEmptyStrings();
            const double writing = juce::jmax (0.001, o.seconds - o.firstWordSeconds);
            t.add ("Time to the first word: " + juce::String (o.firstWordSeconds, 2) + " s");
            t.add ("Speed: " + d1 (counted.size() / writing) + " words a second (" + juce::String (counted.size()) + " words" + (o.tokensPerSecond > 0 ? "; the engine says " + d1 (o.tokensPerSecond) + " tokens a second" : juce::String()) + ")");
            t.add ("Memory held by it: " + gigabytes (memoryOf (s.helper().pid())) + "; " + gigabytes (memoryNow().available) + " still free");
            t.add ({});
            t.add ("Asked: " + juce::String (checkQuestion()));
            t.add ("Answered: " + (words.trim().isNotEmpty() ? words.trim() : juce::String ("(nothing)")));
            if (o.problem.isNotEmpty()) { r.problem = o.problem; t.add ("Stopped by: " + o.problem); }
        }
        // the other model, as far as it can be told without loading it
        for (auto& m : s.list())
            if (m.role == Role::deep)
            {
                const auto p = s.look (m);
                const auto fit = fits (m, memoryNow());
                t.add ({});
                t.add (m.name + ": " + (p.usable() ? juce::String ("its file is here") : juce::String ("its file is not here, or not whole")) + "; it needs " + gigabytes (fit.needs, 0) + " of memory");
            }
        r.text = t.joinIntoString ("\n") + "\n";

        auto where = s.folder().isDirectory() ? s.folder().getChildFile ("exam") : s.given().localFolder.getChildFile ("exam");
        if (! where.createDirectory()) { where = s.given().localFolder.getChildFile ("exam"); where.createDirectory(); }
        r.file = where.getNonexistentChildFile ("Check This Mac " + when.formatted ("%Y-%m-%d %H.%M"), ".txt", false);
        if (! r.file.replaceWithText (r.text, false, false, "\n")) r.file = juce::File();
        return r;
    }
}
