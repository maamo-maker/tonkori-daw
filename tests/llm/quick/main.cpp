// Groups 207, 214, 215 and 216 on their own (tests/llm/quick/CMakeLists.txt). The same files the engine self-test includes.
#include <JuceHeader.h>
#include <iostream>
#include <thread>

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
    if (! ok) ++failures;
}

#include "LlmHelperTests.inc"
#include "LlmLocalTests.inc"
#include "LlmActTests.inc"
#include "LlmExamTests.inc"
#include "LlmUpgradeTests.inc"
#include "GateTests.inc"
#include "LibraryTests.inc"

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::StringArray args;
    for (int i = 0; i < argc; ++i) args.add (argv[i]);
    if (args.contains (llmstandin::flag)) return llmstandin::run (args);
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tonkori-llm-test");
    dir.deleteRecursively();
    dir.createDirectory();
    // "only=209": that group alone
    juce::String only;
    for (auto& a : args) if (a.startsWith ("only=")) only = a.fromFirstOccurrenceOf ("=", false, false);
    int groups = 0;
    auto wanted = [&] (const char* g) { const bool yes = only.isEmpty() || juce::StringArray::fromTokens (only, ",", {}).contains (g); groups += yes ? 1 : 0; return yes; };
    if (wanted ("214")) {
    std::cout << "[214] the helper and the transport" << std::endl;
    llmtest::helperTests (dir);
    llmtest::engineTests (dir);
    }
    if (wanted ("215")) {
    std::cout << "[215] answers in Local, the models, the session first, Check This Mac" << std::endl;
    llmtest::localTests (dir);
    }
    if (wanted ("217")) {
    std::cout << "[217] Acting: a plan first, calls held to their schemas, a fast first answer" << std::endl;
    llmtest::actTests (dir);
    llmtest::actEngineTests (dir);
    }
    if (wanted ("218")) {
    std::cout << "[218] The exam and the upgrades: the paper, the marking, two results side by side" << std::endl;
    llmtest::examTests (dir);
    llmtest::upgradeTests (dir);
    }
    if (wanted ("216")) {
    std::cout << "[216] Unplugged: one gate, the switch, downloads that resume" << std::endl;
    gatetest::tests (dir);
    }
    if (wanted ("209")) {
    std::cout << "[209] The library: the reader, the shelves, the owner's own books, the manuals, the notebook, an answer that looks first" << std::endl;
    librarytest::tests (dir);
    }
    if (groups == 0) { std::cout << "FAIL  there is no group " << only << " here" << std::endl; return 1; }
    std::cout << (failures == 0 ? "ALL PASS" : juce::String (failures) + " FAILURE(S)") << std::endl;
    dir.deleteRecursively();
    return failures == 0 ? 0 : 1;
}
