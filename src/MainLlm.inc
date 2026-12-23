// Tonkori LLM in the app (docs/PLAN-TONKORI-LLM.md), included by MainComponent.cpp:
// - the one service for the whole app (src/llm/LlmService.h), and what it is told of the session: whether it records or
//   plays, and where its audio is
// - Help > Tonkori LLM > Check This Mac, Settings > AI, Help > Licences
// - Tonkori LLM answering while the benchmark plays

// (its two small parts, which MainComponent's destructor must know, are in MainLlmParts.h)

std::shared_ptr<tonkori::llm::Service> MainComponent::getLlm()
{
    if (llmService == nullptr)
    {
        llmSession = std::make_unique<LlmSession> (*this);
        tonkori::llm::Hooks h;
        h.app = juce::File::getSpecialLocation (juce::File::currentApplicationFile);
       #if JUCE_MAC
        h.program = h.app.getChildFile ("Contents/Helpers/Tonkori LLM");
        h.localFolder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Application Support").getChildFile ("Tonkori DAW").getChildFile ("LLM");
       #else
        h.program = juce::File (TONKORI_SOURCE_DIR).getChildFile ("llm-helper/Tonkori LLM");
        h.localFolder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Tonkori DAW").getChildFile ("LLM");
       #endif
        h.recording = [n = llmSession->now] { return n->recording.load(); };
        h.rolling = [n = llmSession->now] { return n->rolling.load(); };
        h.sessionAudio = [n = llmSession->now] { const juce::ScopedLock sl (n->lock); return n->audio; };
        llmService = std::make_shared<tonkori::llm::Service> (props(), h);
    }
    return llmService;
}

void MainComponent::showLlmCheck()
{
    if (llmCheckWindow == nullptr)
        llmCheckWindow = std::make_unique<ToolWindow> ("Check This Mac", new tonkori::ui::LlmCheckPanel (getLlm(), tonkori::build::describe (ProjectInfo::versionString)), true, commandManager.getKeyMappings());
    llmCheckWindow->setVisible (true);
    llmCheckWindow->toFront (true);
}

void MainComponent::showLicences()
{
    if (licencesWindow == nullptr)
        licencesWindow = std::make_unique<ToolWindow> ("Licences", new tonkori::ui::LicencesPanel(), true, commandManager.getKeyMappings());
    licencesWindow->setVisible (true);
    licencesWindow->toFront (true);
}

void MainComponent::showAiSettings()
{
    showSettings (tonkori::ui::SettingsComponent::aiTab);
}

/** The app is closing: whoever waits for an answer stops waiting, and the helper goes. */
void MainComponent::closeLlm()
{
    llmCheckWindow = nullptr;
    licencesWindow = nullptr;
    llmTalker = nullptr;
    if (llmService != nullptr) llmService->shutDown();
    llmService = nullptr;
    llmSession = nullptr;
}

void MainComponent::startLlmTalker() { llmTalker = std::make_unique<LlmTalker> (getLlm()); }
void MainComponent::stopLlmTalker()  { llmTalker = nullptr; }
tonkori::ui::BenchmarkPanel::Host::Llm MainComponent::llmTalkerNow() const
{
    if (llmTalker == nullptr) return { 0, {}, "it was stopped." };
    const juce::ScopedLock sl (llmTalker->shared->lock);
    return { llmTalker->shared->pieces.load(), llmTalker->shared->who, llmTalker->shared->problem };
}
