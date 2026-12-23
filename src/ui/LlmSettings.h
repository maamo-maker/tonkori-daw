#pragma once

#include "LlmPage.h"
#include "LlmLibraryPage.h"
#include "LlmUpgradesPage.h"

/*  Settings > AI: Models, Library, Notebook, Upgrades. */

namespace tonkori::ui
{
    class LlmSettings : public juce::Component
    {
    public:
        enum Page { models, library, notebook, upgrades };

        LlmSettings (std::shared_ptr<llm::Service> service, std::shared_ptr<llm::LibraryKeeper> keeper, std::function<void()> check, std::function<void (bool)> unplug, LlmUpgradesPage::Host up = {}, Page first = models)
            : modelsPage (std::make_unique<LlmPage> (std::move (service), std::move (check), std::move (unplug)))
        {
            setComponentID ("settings.ai.pages");
            if (keeper != nullptr) { libraryPage = std::make_unique<LlmLibraryPage> (keeper); notebookPage = std::make_unique<LlmNotebookPage> (keeper); }
            if (up.upgrades != nullptr) { up.library = [this] { show (library); }; upgradesPage = std::make_unique<LlmUpgradesPage> (std::move (up)); }
            static const char* const names[] { "Models", "Library", "Notebook", "Upgrades" };
            for (int i = 0; i < 4; ++i)
            {
                auto* b = tabs.add (new juce::TextButton (names[i]));
                b->setComponentID ("settings.ai.tab." + juce::String (names[i]).toLowerCase());
                b->setClickingTogglesState (true); b->setRadioGroupId (4102);
                b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 3 ? juce::Button::ConnectedOnRight : 0));
                b->onClick = [this, i] { if (tabs[i]->getToggleState()) show ((Page) i); };
                b->setEnabled (i == 0 || (i == 3 ? upgradesPage != nullptr : keeper != nullptr));
                addAndMakeVisible (b);
            }
            for (auto* v : { &modelsView, &libraryView, &upgradesView }) { v->setScrollBarsShown (true, false); addChildComponent (v); }
            modelsView.setViewedComponent (modelsPage.get(), false);
            if (libraryPage != nullptr) { libraryView.setViewedComponent (libraryPage.get(), false); addChildComponent (*notebookPage); }
            if (upgradesPage != nullptr) upgradesView.setViewedComponent (upgradesPage.get(), false);
            tabs[(int) first]->setToggleState (true, juce::sendNotification);
            show (first);
        }

        void show (Page p)
        {
            if (p == upgrades ? upgradesPage == nullptr : libraryPage == nullptr) p = models;
            shown = p;
            tabs[(int) p]->setToggleState (true, juce::dontSendNotification);
            modelsView.setVisible (p == models);
            libraryView.setVisible (p == library);
            upgradesView.setVisible (p == upgrades);
            if (p == upgrades) upgradesPage->refresh();
            if (notebookPage != nullptr) { notebookPage->setVisible (p == notebook); if (p == notebook) notebookPage->fill(); }
            if (p == library) libraryPage->refreshNow();
            resized();
        }
        Page page() const noexcept { return shown; }
        LlmLibraryPage* libraryShown() const { return libraryPage.get(); }
        LlmUpgradesPage* upgradesShown() const { return upgradesPage.get(); }

        void resized() override
        {
            auto r = getLocalBounds();
            auto top = r.removeFromTop (42).reduced (18, 8);
            for (auto* b : tabs) b->setBounds (top.removeFromLeft (110));
            modelsView.setBounds (r);
            modelsPage->setSize (r.getWidth() - modelsView.getScrollBarThickness(), juce::jmax (r.getHeight(), modelsPage->needed()));
            libraryView.setBounds (r);
            upgradesView.setBounds (r);
            if (upgradesPage != nullptr) upgradesPage->setSize (r.getWidth() - upgradesView.getScrollBarThickness(), upgradesPage->getHeight());
            if (libraryPage != nullptr) { libraryPage->setSize (r.getWidth() - libraryView.getScrollBarThickness(), libraryPage->getHeight()); notebookPage->setBounds (r); }
        }

    private:
        juce::OwnedArray<juce::TextButton> tabs;
        std::unique_ptr<LlmPage> modelsPage;
        std::unique_ptr<LlmLibraryPage> libraryPage;
        std::unique_ptr<LlmNotebookPage> notebookPage;
        std::unique_ptr<LlmUpgradesPage> upgradesPage;
        juce::Viewport modelsView, libraryView, upgradesView;
        Page shown = models;
    };
}
