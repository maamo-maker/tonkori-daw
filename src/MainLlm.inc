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

/** Its library: the reader and the shelves (src/llm/library), looked after in the background from the first time it is asked
    for. The indexes, the notes' copies and the kept conversations are on this Mac's own disk; the shelves are on the drive. */
std::shared_ptr<tonkori::llm::LibraryKeeper> MainComponent::getLibrary()
{
    if (libraryKeeper != nullptr) return libraryKeeper;
    namespace llm = tonkori::llm;
    const auto service = getLlm();
    const auto here = service->given().localFolder;
    const auto app = service->given().app;
    // the small search model is a program of its own beside the one that answers, so that neither puts the other out of memory
    auto h = service->given();
    h.makesCopies = false;
    h.follow = [w = std::weak_ptr<llm::Service> (service)] { const auto s = w.lock(); return s != nullptr ? s->settings() : llm::Settings(); };      // the folder chosen today, not the one at the start
    std::vector<llm::Model> small;
    for (auto& m : service->list()) if (m.role == llm::Role::search) small.push_back (m);
    searchService = std::make_shared<llm::Service> (props(), h, small);

    llm::Librarian::Hooks lh;
    std::weak_ptr<llm::Service> weak = service;
    lh.drive = [weak] { const auto s = weak.lock(); return s != nullptr ? s->folder() : juce::File(); };
    lh.mac = here;
    lh.rolling = h.rolling;
    lh.driveIsBusy = [weak, n = llmSession->now]
    {
        const auto s = weak.lock();
        if (s == nullptr || ! n->rolling.load()) return false;
        juce::File audio;
        { const juce::ScopedLock sl (n->lock); audio = n->audio; }
        const auto folder = s->folder();
        if (audio == juce::File() || folder == juce::File()) return false;
        const auto a = llm::driveOf (audio), b = llm::driveOf (folder);
        return a.device.isNotEmpty() ? a.device == b.device : a.volume == b.volume;
    };
    auto librarian = std::make_shared<llm::Librarian> ([weak, app, here]
    {
        llm::Reader::Folders f;
       #if JUCE_MAC
        f.program = app.getChildFile ("Contents/Helpers/Tonkori Library");
        f.ready = { app.getChildFile ("Contents/Resources/library") };
       #else
        f.program = juce::File (TONKORI_SOURCE_DIR).getChildFile ("library-helper/Tonkori Library");
       #endif
        if (const auto s = weak.lock(); s != nullptr && s->folder() != juce::File()) f.shelves = { s->folder().getChildFile ("library") };
        f.index = here.getChildFile ("library");
        return f;
    }, lh, searchService);
    libraryKeeper = std::make_shared<llm::LibraryKeeper> (librarian);
    return libraryKeeper;
}

void MainComponent::showLlmWindow()
{
    if (hideIfShowing (llmMainWindow.get())) return;
    if (llmMainWindow == nullptr)
    {
        tonkori::ui::LlmWindow::Host h;
        h.service = getLlm();
        h.keeper = getLibrary();
        h.conversations = h.service->given().localFolder.getChildFile ("conversations");
        h.setUp = [this] { showAiSettings(); };
        h.useInSession = [this] (const juce::var& messages, const juce::String& title)
        {
            if (assistantWindow == nullptr || ! assistantWindow->isVisible()) showAssistantWindow();
            if (assistantWindow != nullptr) if (auto* p = dynamic_cast<tonkori::ui::AssistantPanel*> (assistantWindow->getContentComponent())) p->takeOver (messages, title);
        };
        llmMainWindow = std::make_unique<ToolWindow> ("Tonkori LLM", new tonkori::ui::LlmWindow (h), true, commandManager.getKeyMappings());
    }
    llmMainWindow->setVisible (true);
    llmMainWindow->toFront (true);
}

void MainComponent::showLibraryPage (const tonkori::llm::Source& s)
{
    if (libraryPageWindow == nullptr)
    {
        auto* page = new tonkori::ui::LibraryPageView (getLibrary()->librarian, {});
        page->setSize (560, 640);
        libraryPageWindow = std::make_unique<ToolWindow> ("From the library", page, true, commandManager.getKeyMappings());
    }
    libraryPageWindow->setVisible (true);
    libraryPageWindow->toFront (true);
    if (auto* p = dynamic_cast<tonkori::ui::LibraryPageView*> (libraryPageWindow->getContentComponent())) p->show (s);
}

void MainComponent::showLlmCheck()
{
    if (llmCheckWindow == nullptr)
        llmCheckWindow = std::make_unique<ToolWindow> ("Check This Mac", new tonkori::ui::LlmCheckPanel (getLlm(), tonkori::build::describe (ProjectInfo::versionString), getLibrary()->librarian), true, commandManager.getKeyMappings());
    llmCheckWindow->setVisible (true);
    llmCheckWindow->toFront (true);
}

std::shared_ptr<tonkori::llm::Upgrades> MainComponent::getUpgrades()
{
    if (upgrades == nullptr) upgrades = std::make_shared<tonkori::llm::Upgrades> (getLlm(), props(), getLlm()->given().localFolder, tonkori::llm::engineHere(), tonkori::llm::memoryNow().total);
    return upgrades;
}

/** Once a month, by itself (Upgrades.h). On a thread: an answer that does not come holds nobody up. */
void MainComponent::lookForNewerModels()
{
    if (tonkori::net::unplugged() || ! getLlm()->seen().setUp) return;
    std::thread ([u = getUpgrades(), s = getLlm()] { u->lookIfDue ([s] { return s->isClosing(); }); }).detach();
}

tonkori::ui::LlmExamPanel* MainComponent::showExam()
{
    if (examWindow == nullptr)
    {
        tonkori::ui::LlmExamPanel::Host h;
        h.service = getLlm();
        h.library = getLibrary()->librarian;
        h.upgrades = getUpgrades();
        h.build = tonkori::build::describe (ProjectInfo::versionString);
        h.desk = [this] { return std::make_shared<tonkori::llm::exam::ExamDesk> (engine); };
        examWindow = std::make_unique<ToolWindow> ("Exam", new tonkori::ui::LlmExamPanel (h), true, commandManager.getKeyMappings());
    }
    examWindow->setVisible (true);
    examWindow->toFront (true);
    return dynamic_cast<tonkori::ui::LlmExamPanel*> (examWindow->getContentComponent());
}

tonkori::ui::LlmUpgradesPage::Host MainComponent::getUpgradesHost()
{
    tonkori::ui::LlmUpgradesPage::Host h;
    h.service = getLlm();
    h.upgrades = getUpgrades();
    h.keeper = getLibrary();
    h.exam = [this] (const juce::String& id) { if (auto* p = showExam()) p->choose (id); };
    h.compare = [this] (const juce::String& a, const juce::String& b) { if (auto* p = showExam()) p->compareWith (a, b); };
    return h;
}

void MainComponent::showLicences()
{
    if (licencesWindow == nullptr)
        licencesWindow = std::make_unique<ToolWindow> ("Licences", new tonkori::ui::LicencesPanel(), true, commandManager.getKeyMappings());
    licencesWindow->setVisible (true);
    licencesWindow->toFront (true);
}

/** Settings > AI > Unplugged: from here on nothing in Tonkori leaves this Mac, and what was open to elsewhere is closed. */
void MainComponent::setUnplugged (bool on)
{
    tonkori::net::setUnplugged (on, &props());
    if (on)
    {
        if (abletonLinkSync != nullptr && abletonLinkSync->isEnabled()) abletonLinkSync->setEnabled (false);
        if (totalMix != nullptr && totalMix->isOn() && ! tonkori::net::isThisMac (totalMix->settings().host)) { totalMix->client.stop(); totalMix->client.start (totalMix->settings()); }     // refused, and it says so
    }
    else if (totalMix != nullptr && totalMix->isOn() && ! tonkori::net::isThisMac (totalMix->settings().host)) totalMix->client.start (totalMix->settings());
    if (assistantWindow != nullptr)
        if (auto* p = dynamic_cast<tonkori::ui::AssistantPanel*> (assistantWindow->getContentComponent())) p->unpluggedChanged();
    statusBar.flashMessage (on ? "Unplugged: nothing in Tonkori leaves this Mac" : "Unplugged is off");
    menuItemsChanged();
    commandManager.commandStatusChanged();
}

void MainComponent::browse (const juce::String& address)
{
    juce::String refused;
    if (! tonkori::net::browse (address, refused) && refused.isNotEmpty()) statusBar.flashMessage (refused);
}

void MainComponent::showAiSettings()
{
    showAiSettings (tonkori::ui::LlmSettings::models);
}

void MainComponent::showAiSettings (int page)
{
    // open already: turned to that page, not opened again (a download that runs in it goes on)
    if (settingsWindow == nullptr || ! settingsWindow->isVisible()) showSettings (tonkori::ui::SettingsComponent::aiTab);
    settingsWindow->toFront (true);
    if (auto* t = dynamic_cast<tonkori::ui::SettingsComponent*> (settingsWindow->getContentComponent())) t->setCurrentTabIndex (tonkori::ui::SettingsComponent::aiTab);
    if (settingsWindow != nullptr)
        if (auto* tabs = dynamic_cast<tonkori::ui::SettingsComponent*> (settingsWindow->getContentComponent()))
            if (auto* p = dynamic_cast<tonkori::ui::LlmSettings*> (tabs->getTabContentComponent (tonkori::ui::SettingsComponent::aiTab))) p->show ((tonkori::ui::LlmSettings::Page) page);
}

/** The app is closing: whoever waits for an answer stops waiting, and the helper goes. */
void MainComponent::closeLlm()
{
    llmCheckWindow = nullptr;
    examWindow = nullptr;                                            // its sessions are the engine's: they go first
    upgrades = nullptr;
    licencesWindow = nullptr;
    llmMainWindow = nullptr;
    libraryPageWindow = nullptr;
    llmTalker = nullptr;
    if (searchService != nullptr) searchService->shutDown();        // before the keeper: what it is learning stops
    if (libraryKeeper != nullptr) { libraryKeeper->stop(); libraryKeeper->librarian->stop(); }
    libraryKeeper = nullptr;
    searchService = nullptr;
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
