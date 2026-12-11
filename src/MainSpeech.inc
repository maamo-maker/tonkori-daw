//==============================================================================
// Speech-to-Text (Build 52, part 52.4, lane B): Clip > Speech-to-Text. Whisper (MIT) through whisper.cpp (MIT),
// on the Mac only: Transcribe Selected Clips, the Transcript window (search), Separate Clip by Word, the
// transcription lane, the model and its language. Included by MainComponent.cpp.

const tonkori::speech::Model& MainComponent::speechModelChosen()
{
    if (auto* m = tonkori::speech::findModel (props().getValue ("tkWhisperModel"))) return *m;
    return tonkori::speech::defaultModel();
}

void MainComponent::fetchSpeechModel (const tonkori::speech::Model& m, std::function<void()> then)
{
    namespace sp = tonkori::speech;
    auto go = [this, &m, then]
    {
        juce::String problem;
        tonkori::runWithProgress ("Fetching Whisper " + juce::String (m.id) + " (" + juce::String (m.megabytes) + " MB)...", [&] (std::function<bool (double)> progress)
        {
            problem = sp::fetchModel (m, sp::modelFolder(), [&] (double p, const juce::String&) { return progress (p); });
            return problem.isEmpty();
        });
        if (problem == "cancelled" || tonkori::progressWasCancelled()) { statusBar.flashMessage ("Model fetch cancelled"); return; }
        if (! sp::weightsPresent (m))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Speech-to-Text", "The model could not be fetched:\n\n" + problem);
            return;
        }
        if (problem.isNotEmpty()) statusBar.flashMessage (problem);          // the weights came; only Core ML did not
        else statusBar.flashMessage ("Whisper " + juce::String (m.id) + " is on this Mac" + (sp::coreMlPresent (m) ? ", with its Core ML encoder" : ""));
        if (then) then();
    };
    if (tonkori::testing::robotActive()) { statusBar.flashMessage ("Speech-to-Text: the model is not on this Mac (the robot does not fetch it)"); return; }
    auto* aw = new juce::AlertWindow ("Speech-to-Text",
        "Transcribing needs Whisper's " + juce::String (m.label) + " on this Mac. It comes once from the whisper.cpp project (Hugging Face), "
        "about " + juce::String (m.megabytes) + " MB, checked against its published SHA-1, into\n" + sp::modelFolder().getFullPathName()
        + "\n\nThe audio itself never leaves this Mac.", juce::MessageBoxIconType::QuestionIcon);
    aw->addButton ("Fetch", 1, KP (KP::returnKey));
    aw->addButton ("Cancel", 0, KP (KP::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([go] (int r) { if (r == 1) go(); }), true);
}

void MainComponent::transcribeSelectedClips()
{
    namespace sp = tonkori::speech;
    if (edit == nullptr) return;
    // the clips: those selected, else the audio clips of the selected tracks
    juce::Array<te::WaveAudioClip*> clips;
    for (auto* c : selectionManager.getItemsOfType<te::WaveAudioClip>()) clips.add (c);
    if (clips.isEmpty())
        for (auto* t : getSelectedTracks())
            if (auto* ct = dynamic_cast<te::ClipTrack*> (t))
                for (auto* c : tonkori::takes::clipsOnLane (*ct, 0))
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c)) clips.add (wc);
    if (clips.isEmpty()) { statusBar.flashMessage ("Select the clips to transcribe (or their tracks)"); return; }

    const auto& model = speechModelChosen();
    if (! sp::weightsPresent (model)) { fetchSpeechModel (model, [this] { transcribeSelectedClips(); }); return; }

    // each file once: a transcript belongs to the file, and every clip of it shows it
    juce::Array<juce::File> files;
    for (auto* c : clips)
    {
        const auto f = c->getOriginalFile();
        auto had = sp::transcriptOf (*edit, f.getFullPathName());
        if (f.existsAsFile() && (had == nullptr || ! had->matchesFile (f) || had->model != juce::String (model.id))) files.addIfNotAlreadyThere (f);
    }
    if (files.isEmpty()) { statusBar.flashMessage ("Already transcribed with " + juce::String (model.id) + ": View the words in Clip > Speech-to-Text > Transcript"); return; }

    sp::Options o;
    o.language = props().getValue ("tkWhisperLanguage", "auto");
    o.useCoreMl = props().getBoolValue ("tkWhisperCoreMl", true);
    std::vector<sp::Result> results;
    auto& fm = engine.getAudioFileFormatManager().readFormatManager;
    tonkori::runWithProgress ("Transcribing " + juce::String (files.size()) + " file" + (files.size() == 1 ? "" : "s") + " with Whisper " + juce::String (model.id) + "...",
                              [&] (std::function<bool (double)> progress)
    {
        for (int i = 0; i < files.size(); ++i)
        {
            auto r = sp::transcribeFile (files[i], fm, model, sp::modelFolder(), o, [&] (double p) { return progress ((i + p) / files.size()); });
            const bool stop = r.cancelled;
            results.push_back (std::move (r));
            if (stop) return false;
        }
        return true;
    });
    int words = 0, done = 0;
    double secs = 0;
    bool coreMl = false;
    juce::StringArray problems;
    for (auto& r : results)
    {
        if (r.cancelled) continue;
        if (r.error.isNotEmpty()) { problems.add (r.error); continue; }
        sp::store (*edit, r.transcript);
        words += (int) r.transcript.words.size();
        secs += r.seconds;
        coreMl = coreMl || r.usedCoreMl;
        ++done;
    }
    if (done > 0 && ! sp::laneShown (*edit)) sp::setLaneShown (*edit, true);
    statusBar.flashMessage (done == 0 ? juce::String (tonkori::progressWasCancelled() ? "Transcription cancelled" : "Nothing transcribed")
                                      : "Transcribed " + juce::String (done) + " file" + (done == 1 ? "" : "s") + ": " + juce::String (words) + " words in "
                                        + juce::String (secs, 1) + " s (" + (coreMl ? "Core ML" : "CPU") + ", Whisper " + model.id + ")");
    if (! problems.isEmpty() && ! tonkori::testing::robotActive())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Speech-to-Text", problems.joinIntoString ("\n\n"));
    if (transcriptPanel != nullptr) transcriptPanel->refresh();
    if (view) view->changed();
}

void MainComponent::separateSelectedByWord()
{
    namespace sp = tonkori::speech;
    if (edit == nullptr) return;
    juce::Array<te::WaveAudioClip*> clips;
    for (auto* c : selectionManager.getItemsOfType<te::WaveAudioClip>())
        if (tonkori::takes::laneOf (*c) == 0) clips.add (c);
    if (clips.isEmpty()) { statusBar.flashMessage ("Select the transcribed clips to separate by word"); return; }
    edit->getUndoManager().beginNewTransaction ("Separate Clip by Word");
    selectionManager.deselectAll();
    int pieces = 0, words = 0;
    juce::StringArray problems;
    for (auto* c : clips)
    {
        const auto r = sp::separateByWord (*edit, *c, engine.getAudioFileFormatManager().readFormatManager);
        if (r.problem.isNotEmpty()) problems.add (r.problem);
        pieces += r.pieces;
        words += r.words;
    }
    statusBar.flashMessage (pieces > 0 ? "Separated by word: " + juce::String (words) + " words, " + juce::String (pieces) + " clips" + (problems.isEmpty() ? juce::String() : ". " + problems.joinIntoString ("; "))
                                       : problems.joinIntoString ("; "));
    if (view) view->changed();
}

void MainComponent::showTranscript (bool focusSearch)
{
    namespace sp = tonkori::speech;
    using Panel = tonkori::ui::TranscriptPanel;
    if (! focusSearch && hideIfShowing (transcriptWindow.get())) return;
    if (transcriptWindow == nullptr)
    {
        Panel::Host h;
        h.search = [this] (const juce::String& q)
        {
            std::vector<Panel::Row> rows;
            if (edit == nullptr) return rows;
            for (auto& hit : sp::searchSession (*edit, q))
                rows.push_back ({ hit.start, hit.end, hit.said, hit.track->getName() + ": " + hit.clip->getName(), hit.clip, hit.track });
            return rows;
        };
        h.selectedWords = [this]
        {
            std::vector<Panel::Row> rows;
            if (edit == nullptr) return rows;
            auto sel = selectionManager.getItemsOfType<te::WaveAudioClip>();
            if (sel.isEmpty()) return rows;
            auto* c = sel.getFirst();
            auto tr = sp::transcriptOf (*edit, *c);
            if (tr == nullptr) return rows;
            const auto [from, to] = sp::sourceRange (*c);
            for (auto i : tr->wordsBetween (from, to))
            {
                const auto& w = tr->words[(size_t) i];
                rows.push_back ({ sp::toTimeline (*c, w.start), sp::toTimeline (*c, w.end), w.text, c->getName(), c, c->getTrack() });
            }
            return rows;
        };
        h.jump = [this] (const Panel::Row& r)
        {
            if (edit == nullptr || view == nullptr) return;
            const auto a = te::TimePosition::fromSeconds (r.start), b = te::TimePosition::fromSeconds (r.end);
            if (r.clip != nullptr) selectionManager.selectOnly (r.clip);
            view->timeSelection = te::TimeRange (a, b);
            locateLive (a);
            view->changed();
        };
        h.transcribe = [this] { transcribeSelectedClips(); };
        h.separate = [this] { separateSelectedByWord(); };
        h.status = [this]
        {
            const auto& m = speechModelChosen();
            const bool here = sp::weightsPresent (m);
            return "Whisper " + juce::String (m.id) + (here ? (sp::coreMlPresent (m) && props().getBoolValue ("tkWhisperCoreMl", true) ? " on Core ML" : " on the CPU")
                                                             : " (fetched when first used)") + ". Nothing leaves this Mac.";
        };
        h.laneShown = [this] { return edit != nullptr && sp::laneShown (*edit); };
        h.setLane = [this] (bool on) { if (edit != nullptr) { sp::setLaneShown (*edit, on); if (view) view->changed(); } };
        h.modelId = [this] { return juce::String (speechModelChosen().id); };
        h.setModel = [this] (const juce::String& id) { props().setValue ("tkWhisperModel", id); };
        h.language = [this] { return props().getValue ("tkWhisperLanguage", "auto"); };
        h.setLanguage = [this] (const juce::String& l) { props().setValue ("tkWhisperLanguage", l); };
        h.formatTime = [this] (double s) { return view != nullptr ? view->format (te::TimePosition::fromSeconds (s)) : juce::String (s, 3); };
        auto* panel = new Panel (std::move (h));
        transcriptPanel = panel;
        transcriptWindow = std::make_unique<ToolWindow> ("Transcript", panel, true, commandManager.getKeyMappings());
    }
    transcriptWindow->setVisible (true);
    transcriptWindow->toFront (true);
    if (focusSearch && transcriptPanel != nullptr) transcriptPanel->focusSearch();
}

juce::PopupMenu MainComponent::speechMenu()
{
    namespace sp = tonkori::speech;
    juce::PopupMenu m;
    for (auto id : { Cmd::transcribeClips, Cmd::separateByWord, Cmd::transcriptWindow, Cmd::findInTranscripts, Cmd::transcriptLane })
        m.addCommandItem (&commandManager, id);
    m.addSeparator();
    juce::PopupMenu models, languages;
    const auto chosen = juce::String (speechModelChosen().id);
    for (auto& mm : sp::models())
    {
        const juce::String id (mm.id);
        models.addItem (juce::String (mm.label) + (sp::weightsPresent (mm) ? "" : "  (fetched when first used)"), true, id == chosen,
                        [this, id] { props().setValue ("tkWhisperModel", id); statusBar.flashMessage ("Speech-to-Text model: Whisper " + id); });
    }
    models.addSeparator();
    models.addItem ("Fetch the Chosen Model Now", ! sp::weightsPresent (speechModelChosen()), false, [this] { fetchSpeechModel (speechModelChosen(), {}); });
    if (sp::builtWithCoreMl())
        models.addItem ("Use Core ML (Neural Engine)", true, props().getBoolValue ("tkWhisperCoreMl", true),
                        [this] { props().setValue ("tkWhisperCoreMl", ! props().getBoolValue ("tkWhisperCoreMl", true)); sp::unloadModel(); });
    m.addSubMenu ("Model", models);
    const auto lang = props().getValue ("tkWhisperLanguage", "auto");
    const auto codes = tonkori::ui::TranscriptPanel::languages();
    const auto names = tonkori::ui::TranscriptPanel::languageNames();
    for (int i = 0; i < codes.size(); ++i)
        languages.addItem (names[i], true, codes[i] == lang, [this, code = codes[i]] { props().setValue ("tkWhisperLanguage", code); });
    m.addSubMenu ("Language", languages);
    return m;
}
