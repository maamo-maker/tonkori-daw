// Lane D, Build 55: File > Export > Tonkori Immersive Stems... Included by MainComponent.cpp.
//
// The dialog (layouts, word length, range), then the name and folder, then one render of the speaker bus per layout,
// each written as a multichannel Broadcast Wave file naming its speakers (src/immersive/Stems.h). Each render and each
// file has its progress window with Cancel; the session's output layout and monitor are put back afterwards.

void MainComponent::exportImmersiveStems()
{
    if (edit == nullptr) return;
    namespace st = tonkori::immersive::stems;
    if (tonkori::immersive::engine::speakerBus (*edit) == nullptr)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Tonkori Immersive Stems",
                                                "This session has no Tonkori Immersive speaker bus yet. Select a track and choose Track > Tonkori Immersive > "
                                                "Make Object (or one of the Make Bed items): its objects and beds play through the speaker bus, which these stems are made from.");
        return;
    }
    if (edit->getLength() <= te::TimeDuration()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Tonkori Immersive Stems", "The session is empty."); return; }

    // the layouts ticked last time; at first, the session's own layout if it is one of them, else 7.1.4
    auto ticked = juce::StringArray::fromTokens (props().getValue ("tkImmersiveStems"), ",", {});
    ticked.removeEmptyStrings();
    if (ticked.isEmpty())
    {
        const auto own = tonkori::immersive::scene::outputLayout (*edit).id;
        ticked.add (st::layout (own) != nullptr ? own : juce::String ("7.1.4"));
    }
    const bool hasRange = view && view->timeSelection.has_value();
    auto panel = std::make_shared<tonkori::ui::ImmersiveStemsPanel> (ticked, props().getIntValue ("tkImmersiveStemsBits", 24), hasRange);
    auto* aw = new juce::AlertWindow ("Tonkori Immersive Stems",
                                      "The speaker bus, rendered to each layout you tick: one multichannel Broadcast Wave file per layout, "
                                      "named by its layout. Each file names its speakers in channel order (its iXML track list and its BWF description). "
                                      "The monitor's trims, delays and solos are left out.", juce::MessageBoxIconType::NoIcon, this);
    aw->addCustomComponent (panel.get());
    aw->addButton ("Export...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MainComponent> (this), panel] (int r)
    {
        if (r == 0 || safe == nullptr || safe->edit == nullptr) return;
        auto& self = *safe;
        const auto c = panel->choice();
        if (c.layouts.isEmpty()) { self.statusBar.flashMessage ("Tonkori Immersive Stems: tick at least one layout"); return; }
        self.props().setValue ("tkImmersiveStems", c.layouts.joinIntoString (","));
        self.props().setValue ("tkImmersiveStemsBits", c.bits);
        const te::TimeRange range = c.timeSelection && self.view && self.view->timeSelection ? *self.view->timeSelection
                                                                                             : te::TimeRange (0_tp, te::TimePosition::fromSeconds (self.edit->getLength().inSeconds()));
        auto start = self.getSessionsFolder().getParentDirectory().getChildFile ("Exports");
        start.createDirectory();
        self.chooser = self.makeChooser ("Tonkori Immersive stems: the name and folder (each file adds its layout, \"7.1.4\")", start.getChildFile (self.exportName()), "*.wav");
        self.chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles, [safe, c, range] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || safe->edit == nullptr) return;
            auto& me = *safe;
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            st::Options o;
            o.layouts = c.layouts;
            o.bits = c.bits;
            o.sampleRate = me.engine.getDeviceManager().getSampleRate() > 0 ? me.engine.getDeviceManager().getSampleRate() : 48000.0;
            o.range = range;
            o.folder = f.getParentDirectory();
            o.baseName = f.getFileNameWithoutExtension();
            o.runJob = [] (const juce::String& title, std::function<bool (std::function<bool (double)>)> work) { return tonkori::runWithProgress (title, work); };
            o.cancelled = [] { return tonkori::progressWasCancelled(); };
            const auto result = st::exportStems (*me.edit, o);
            if (result.error.isNotEmpty())
            {
                if (result.error == "Cancelled." || result.error.endsWith ("cancelled")) me.statusBar.flashMessage ("Tonkori Immersive stems cancelled: the files finished so far are kept");
                else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Tonkori Immersive Stems", result.error);
                return;
            }
            juce::StringArray names;
            for (auto& file : result.files) names.add (file.getFileName());
            me.statusBar.flashMessage ("Tonkori Immersive stems: " + names.joinIntoString (", ") + " in " + o.folder.getFileName());
        });
    }), true);
}
