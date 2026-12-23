// Groups 214 and 215 on their own (tests/llm/quick/CMakeLists.txt). The same files the engine self-test includes.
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
#include "GateTests.inc"

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::StringArray args;
    for (int i = 0; i < argc; ++i) args.add (argv[i]);
    if (args.contains (llmstandin::flag)) return llmstandin::run (args);
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tonkori-llm-test");
    dir.deleteRecursively();
    dir.createDirectory();
    std::cout << "[214] the helper and the transport" << std::endl;
    llmtest::helperTests (dir);
    llmtest::engineTests (dir);
    std::cout << "[215] answers in Local, the models, the session first, Check This Mac" << std::endl;
    llmtest::localTests (dir);
    std::cout << "[216] Unplugged: one gate, the switch, downloads that resume" << std::endl;
    gatetest::tests (dir);
    std::cout << (failures == 0 ? "ALL PASS" : juce::String (failures) + " FAILURE(S)") << std::endl;
    dir.deleteRecursively();
    return failures == 0 ? 0 : 1;
}
