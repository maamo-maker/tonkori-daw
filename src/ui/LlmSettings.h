#pragma once

#include "LlmPage.h"
#include "LlmLibraryPage.h"

/*  Settings > AI: Models, Library, Notebook. */

namespace tonkori::ui
{
    class LlmSettings : public juce::Component
    {
    public:
        enum Page { models, library, notebook };

        LlmSettings (std::shared_ptr<llm::Service> service, std::shared_ptr<llm::LibraryKeeper> keeper, std::function<void()> check, std::function<void (bool)> unplug, Page first = models)
            : modelsPage (std::make_unique<LlmPage> (std::move (service), std::move (check), std::move (unplug)))
        {
            setComponentID ("settings.ai.pages");
            if (keeper != nullptr) { libraryPage = std::make_unique<LlmLibraryPage> (keeper); notebookPage = std::make_unique<LlmNotebookPage> (keeper); }
            static const char* const names[] { "Models", "Library", "Notebook" };
            for (int i = 0; i < 3; ++i)
            {
                auto* b = tabs.add (new juce::TextButton (names[i]));
                b->setComponentID ("settings.ai.tab." + juce::String (names[i]).toLowerCase());
                b->setClickingTogglesState (true); b->setRadioGroupId (4102);
                b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
                b->onClick = [this, i] { if (tabs[i]->getToggleState()) show ((Page) i); };
                b->setEnabled (i == 0 || keeper != nullptr);
                addAndMakeVisible (b);
            }
            for (auto* v : { &modelsView, &libraryView }) { v->setScrollBarsShown (true, false); addChildComponent (v); }
            modelsView.setViewedComponent (modelsPage.get(), false);
            if (libraryPage != nullptr) { libraryView.setViewedComponent (libraryPage.get(), false); addChildComponent (*notebookPage); }
            tabs[(int) first]->setToggleState (true, juce::sendNotification);
            show (first);
        }

        void show (Page p)
        {
            if (libraryPage == nullptr) p = models;
            shown = p;
            tabs[(int) p]->setToggleState (true, juce::dontSendNotification);
            modelsView.setVisible (p == models);
            libraryView.setVisible (p == library);
            if (notebookPage != nullptr) { notebookPage->setVisible (p == notebook); if (p == notebook) notebookPage->fill(); }
            if (p == library) libraryPage->refreshNow();
            resized();
        }
        Page page() const noexcept { return shown; }
        LlmLibraryPage* libraryShown() const { return libraryPage.get(); }

        void resized() override
        {
            auto r = getLocalBounds();
            auto top = r.removeFromTop (42).reduced (18, 8);
            for (auto* b : tabs) b->setBounds (top.removeFromLeft (110));
            modelsView.setBounds (r);
            modelsPage->setSize (r.getWidth() - modelsView.getScrollBarThickness(), juce::jmax (r.getHeight(), modelsPage->needed()));
            libraryView.setBounds (r);
            if (libraryPage != nullptr) { libraryPage->setSize (r.getWidth() - libraryView.getScrollBarThickness(), libraryPage->getHeight()); notebookPage->setBounds (r); }
        }

    private:
        juce::OwnedArray<juce::TextButton> tabs;
        std::unique_ptr<LlmPage> modelsPage;
        std::unique_ptr<LlmLibraryPage> libraryPage;
        std::unique_ptr<LlmNotebookPage> notebookPage;
        juce::Viewport modelsView, libraryView;
        Page shown = models;
    };
}
