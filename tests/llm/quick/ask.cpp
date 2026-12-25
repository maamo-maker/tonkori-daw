// Asks Tonkori LLM real questions with the real models and real shelves, outside the app, and writes down everything it did:
// the searches it wrote, what was found and with what figures, the answer, its sources, what no page has. For
// .github/workflows/llm-library-proof.yml and by hand; the app's own exam is stage 4.
//   TonkoriLlmAsk drive=DIR mac=DIR engine=PROGRAM reader=PROGRAM [model=quick] [only=plan] questions=FILE
#include <JuceHeader.h>
#include <iostream>
#include "llm/LlmLocal.h"
#include "llm/library/LibraryKeeper.h"

namespace llm = tonkori::llm;

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    std::map<juce::String, juce::String> a;
    for (int i = 1; i < argc; ++i) { const juce::String s = juce::String::fromUTF8 (argv[i]); a[s.upToFirstOccurrenceOf ("=", false, false)] = s.fromFirstOccurrenceOf ("=", false, false); }
    const juce::File drive (a["drive"]), mac (a["mac"]);
    mac.createDirectory();
    juce::PropertiesFile::Options po; po.millisecondsBeforeSaving = -1;
    juce::PropertiesFile props (mac.getChildFile ("settings.xml"), po);
    llm::Settings s; s.folder = drive; s.model = a["model"].isNotEmpty() ? a["model"] : juce::String ("quick"); for (auto& [id, on] : s.keepCopy) on = false;
    s.threads = juce::SystemStats::getNumCpus();
    llm::saveSettings (props, s);
    llm::Hooks h;
    h.program = juce::File (a["engine"]); h.localFolder = mac; h.tickMs = 0; h.silentMs = 600000;
    h.memory = [] { return llm::MemoryNow { 64000000000, 48000000000, 0 }; };        // the machine's own guard is not what is asked here
    auto service = std::make_shared<llm::Service> (props, h);
    std::vector<llm::Model> small; for (auto& m : service->list()) if (m.role == llm::Role::search) small.push_back (m);
    auto search = std::make_shared<llm::Service> (props, h, small);
    llm::Librarian::Hooks lh; lh.drive = [&] { return drive; }; lh.mac = mac; lh.searchMs = 120000;
    auto library = std::make_shared<llm::Librarian> ([&] { llm::Reader::Folders f; f.program = juce::File (a["reader"]); f.shelves = { drive.getChildFile ("library") }; f.index = mac.getChildFile ("library"); return f; }, lh, search);

    auto now = [] { return juce::Time::getMillisecondCounterHiRes() / 1000.0; };
    const auto t0 = now();
    juce::String last;
    const llm::Say say = [&last] (const juce::String& l, double) { const auto w = l.upToFirstOccurrenceOf (":", false, false); if (w != last) std::cout << "  .. " << l << std::endl; last = w; };
    while (library->tend ({}, say)) {}
    std::cout << "== the library, ready after " << juce::String (now() - t0, 1) << " s; the search model " << (library->meaning.isThere() ? "is" : "is not") << " here" << std::endl;
    for (auto& o : library->shelves.open()) std::cout << "   " << o.row->name << ", " << o.edition << std::endl;
    for (auto& i : library->reader.indexes()) std::cout << "   index " << i << ": " << library->meaning.known (i) << " passages by meaning" << std::endl;

    llm::Local::Host host;
    host.sessionOpen = [&a] { return a["session"] == "yes"; };
    host.log = [] (const juce::String& l) { if (l.contains ("searches")) std::cout << "   " << l << std::endl; };
    llm::Local talk (service, {}, host, library);
    for (auto& q : juce::StringArray::fromLines (juce::File (a["questions"]).loadFileAsString()))
    {
        if (q.trim().isEmpty() || q.startsWith ("#")) continue;
        const bool longer = q.startsWith ("longer: ");
        std::cout << "\n== " << q << std::endl;
        const auto o = talk.ask (longer ? q.substring (8) : q, longer);
        std::cout << "   about: " << o.looked.about << "; program: " << o.looked.program << "; searches: " << o.looked.searches.joinIntoString (" | ") << std::endl;
        std::cout << "   planned in " << juce::String (o.looked.planSeconds, 1) << " s, searched in " << juce::String (o.looked.searchSeconds, 1) << " s, first word after " << juce::String (o.firstWordSeconds, 1) << " s, all in " << juce::String (o.seconds, 1) << " s (" << juce::String (o.tokensPerSecond, 1) << " tokens a second)" << std::endl;
        for (auto& x : o.looked.sources) std::cout << "   [" << x.number << "]" << (x.cited ? "* " : "  ") << llm::Librarian::whereWords (x) << "  words " << juce::String (x.words, 2) << ", meaning " << juce::String (x.alike, 2) << " | " << x.text.substring (0, 90).replace ("\n", " ") << std::endl;
        if (o.looked.notice.isNotEmpty()) std::cout << "   notice: " << o.looked.notice << std::endl;
        std::cout << o.answer.trim() << std::endl;
        juce::StringArray m; for (auto& x : o.marks) m.add (juce::String::fromUTF8 (x.text.c_str()));
        std::cout << "   " << (o.notChecked() ? "from memory, not checked" : m.isEmpty() ? "every name, date and number is in its pages" : "from memory, not checked: " + m.joinIntoString ("; ")) << (o.problem.isNotEmpty() ? "   PROBLEM: " + o.problem : juce::String()) << std::endl;
        if (a["fresh"] != "no") talk.clear();
    }
    library->stop();
    search->shutDown(); service->shutDown();
    return 0;
}
