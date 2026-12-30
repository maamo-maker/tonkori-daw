// Included by MainComponent.cpp. Build 61, music tools (lane C): Window > Clip Launcher, Window > Sketch, and
// File > Export > Print Score to PDF.... The models are in music/; the panels in ui/ClipLauncherWindow.h and
// ui/SketchWindow.h. The panels ask for the session each time, so a session opened later is the one they use.

#include "ui/ClipLauncherWindow.h"
#include "ui/SketchWindow.h"
#include "music/ScorePdf.h"

te::Clip* MainComponent::selectedClipForTools()
{
    for (auto* c : selectionManager.getSelectedObjects().getItemsOfType<te::Clip>())
        if (c->getClipSlot() == nullptr) return c;
    return nullptr;
}

/** The clip launcher's pads: made with the first session, and kept from one to the next. What they are is the Mac's, not a session's. */
void MainComponent::makePadLauncher()
{
    if (padLauncher != nullptr) { padLauncher->firstTrack = padLauncher->firstScene = 0; padLauncher->pads.lightsUnknown(); return; }
    padLauncher = std::make_unique<tonkori::launcher::PadLauncher> ([this] { return edit.get(); }, [this] { return slotRecorder.get(); });
    padLauncher->tell = [this] (const juce::String& s) { statusBar.flashMessage (s); };
    padLauncher->recordBars = props().getDoubleValue ("tkSlotRecordBars", 0.0);
    padLauncher->pads.setLayout (tonkori::pads::Layout::fromText (props().getValue ("tkLaunchPads")));
    padLauncher->pads.setOn (props().getBoolValue ("tkLaunchPadsOn", false));
    padLauncher->onChange = [this]
    {
        props().setValue ("tkLaunchPads", padLauncher->pads.getLayout().toText());
        props().setValue ("tkLaunchPadsOn", padLauncher->pads.isOn());
        props().setValue ("tkSlotRecordBars", padLauncher->recordBars);
    };
}

void MainComponent::showClipLauncher()
{
    if (clipLauncherWindow == nullptr)
    {
        tonkori::ui::ClipLauncherPanel::Hooks h;
        h.edit = [this] { return edit.get(); };
        h.selectedClip = [this] { return selectedClipForTools(); };
        h.recorder = [this] { return slotRecorder.get(); };
        h.pads = padLauncher.get();
        h.openClip = [this] (te::Clip& c)
        {
            if (auto* mc = dynamic_cast<te::MidiClip*> (&c)) openMidiEditor (*mc, 0);
            else statusBar.flashMessage ("Audio is edited where it lies in the arrangement");
        };
        h.showClip = [this] (te::Clip& c)
        {
            selectionManager.selectOnly (&c);
            if (view == nullptr || arrange == nullptr) return;
            const auto at = c.getPosition();
            const double shown = (arrange->getWidth() - tonkori::ui::ArrangeView::headerWidth) / view->pixelsPerSecond;
            if (at.getStart().inSeconds() < view->viewStart || at.getStart().inSeconds() > view->viewStart + shown * 0.9)
            {
                view->viewStart = juce::jmax (0.0, at.getStart().inSeconds() - shown * 0.1);
                view->userMovedView();
            }
            view->changed();
        };
        clipLauncherWindow = std::make_unique<ToolWindow> ("Clip Launcher", new tonkori::ui::ClipLauncherPanel (h), true, commandManager.getKeyMappings());
    }
    if (edit != nullptr) tonkori::launcher::ensureGrid (*edit, std::max (1, tonkori::launcher::numScenes (*edit)));
    clipLauncherWindow->setVisible (! clipLauncherWindow->isVisible());
}

void MainComponent::showSketch()
{
    if (sketchWindow == nullptr)
    {
        tonkori::ui::SketchPanel::Hooks h;
        h.edit = [this] { return edit.get(); };
        h.selectedClip = [this] { return selectedClipForTools(); };
        h.selectedTrack = [this]() -> te::AudioTrack*
        {
            for (auto* t : selectionManager.getSelectedObjects().getItemsOfType<te::AudioTrack>()) return t;
            if (auto* c = selectedClipForTools()) return dynamic_cast<te::AudioTrack*> (c->getTrack());
            return nullptr;
        };
        h.insertPoint = [this] { return insertMarker(); };
        h.chooseAudioFile = [this] (std::function<void (juce::File)> then)
        {
            chooser = makeChooser ("Add an audio loop to the Sketch", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.mp3");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [then] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) then (fc.getResult()); });
        };
        sketchWindow = std::make_unique<ToolWindow> ("Sketch", new tonkori::ui::SketchPanel (h), true, commandManager.getKeyMappings());
    }
    sketchWindow->setVisible (! sketchWindow->isVisible());
}

void MainComponent::printScore()
{
    if (edit == nullptr) return;
    auto* mc = dynamic_cast<te::MidiClip*> (selectedClipForTools());
    if (mc == nullptr) { statusBar.flashMessage ("Select a MIDI clip to print its score"); return; }
    const auto current = tonkori::session::editFile (*edit);
    chooser = makeChooser ("Print Score to PDF", current.getSiblingFile (mc->getName() + " score.pdf"), "*.pdf");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<MainComponent> (this), clip = te::MidiClip::Ptr (mc)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr || fc.getResult() == juce::File()) return;
                              const auto f = fc.getResult().withFileExtension ("pdf");
                              juce::String err;
                              const auto pages = tonkori::scorepdf::pages (*clip, clip->getName(), {});
                              if (tonkori::scorepdf::writePdf (pages, f, {}, err))
                                  safe->statusBar.flashMessage ("Score printed to " + f.getFileName() + " (" + juce::String ((int) pages.size()) + (pages.size() == 1 ? " page)" : " pages)"));
                              else
                                  safe->statusBar.flashMessage ("Could not print the score: " + err);
                          });
}
