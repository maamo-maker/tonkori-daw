#pragma once

#include <JuceHeader.h>
#include "ui/Theme.h"
#include "speech/SpeechEdit.h"
#include "speech/Recognizer.h"

/*  Clip > Speech-to-Text > Transcript...: search every transcript in the session (case, accents and punctuation
    do not count; type a phrase), each hit with its time, track and the words around it; a click goes there and
    selects what was said. With the search box empty it reads out the selected clip's words, a line each.
    Below: Transcribe Selected Clips, Separate Clip by Word, the transcription lane, and the model and language. */

namespace tonkori::ui
{
    class TranscriptPanel : public juce::Component, private juce::ListBoxModel, private juce::Timer
    {
    public:
        struct Row
        {
            double start = 0, end = 0;              // timeline seconds
            juce::String text, where;
            tracktion::WaveAudioClip* clip = nullptr;
            tracktion::Track* track = nullptr;
        };

        struct Host
        {
            std::function<std::vector<Row> (const juce::String&)> search;        // the hits of a phrase
            std::function<std::vector<Row>()> selectedWords;                    // the selected clip's words
            std::function<void (const Row&)> jump;
            std::function<void()> transcribe, separate;
            std::function<juce::String()> status;
            std::function<bool()> laneShown;
            std::function<void (bool)> setLane;
            std::function<juce::String()> modelId;
            std::function<void (const juce::String&)> setModel;
            std::function<juce::String()> language;
            std::function<void (const juce::String&)> setLanguage;
            std::function<juce::String (double)> formatTime;
        };

        explicit TranscriptPanel (Host h) : host (std::move (h))
        {
            addAndMakeVisible (searchBox);
            searchBox.setTextToShowWhenEmpty ("Search the transcripts: a word or a phrase", colours::textFaint);
            searchBox.onTextChange = [this] { refresh(); };
            searchBox.onReturnKey = [this] { if (! rows.empty()) host.jump (rows.front()); };
            addAndMakeVisible (list);
            list.setModel (this);
            list.setRowHeight (22);
            list.setColour (juce::ListBox::backgroundColourId, colours::panel);
            for (auto* b : { &transcribe, &separate }) addAndMakeVisible (b);
            transcribe.onClick = [this] { if (host.transcribe) host.transcribe(); };
            separate.onClick = [this] { if (host.separate) host.separate(); };
            addAndMakeVisible (lane);
            lane.setToggleState (host.laneShown && host.laneShown(), juce::dontSendNotification);
            lane.onClick = [this] { if (host.setLane) host.setLane (lane.getToggleState()); };
            addAndMakeVisible (model);
            int id = 1;
            for (auto& m : tonkori::speech::models())
            {
                model.addItem (juce::String (m.label) + (tonkori::speech::weightsPresent (m) ? "" : "  (to fetch)"), id);
                if (host.modelId && host.modelId() == m.id) model.setSelectedId (id, juce::dontSendNotification);
                ++id;
            }
            model.onChange = [this]
            {
                const int i = model.getSelectedId() - 1;
                if (i >= 0 && i < (int) tonkori::speech::models().size() && host.setModel) host.setModel (tonkori::speech::models()[(size_t) i].id);
            };
            addAndMakeVisible (language);
            for (int i = 0; i < languages().size(); ++i) language.addItem (languageNames()[i], i + 1);
            language.setSelectedId (juce::jmax (0, languages().indexOf (host.language ? host.language() : "auto")) + 1, juce::dontSendNotification);
            language.onChange = [this] { if (host.setLanguage) host.setLanguage (languages()[language.getSelectedId() - 1]); };
            addAndMakeVisible (statusLabel);
            statusLabel.setColour (juce::Label::textColourId, colours::textDim);
            statusLabel.setFont (juce::FontOptions (12.0f));
            setSize (720, 460);
            refresh();
            startTimerHz (2);
        }

        void focusSearch()      { searchBox.grabKeyboardFocus(); searchBox.selectAll(); }
        void setQuery (const juce::String& q) { searchBox.setText (q, true); refresh(); }
        int numRowsShown() const { return (int) rows.size(); }
        void refresh()
        {
            const auto q = searchBox.getText().trim();
            rows = q.isNotEmpty() ? (host.search ? host.search (q) : std::vector<Row> {}) : (host.selectedWords ? host.selectedWords() : std::vector<Row> {});
            heading = q.isNotEmpty() ? juce::String ((int) rows.size()) + (rows.size() == 1 ? " place" : " places") + " where \"" + q + "\" is said"
                                     : (rows.empty() ? juce::String ("Select a transcribed clip to read it, or search above") : "The selected clip's words");
            list.updateContent();
            list.repaint();
            repaint();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            searchBox.setBounds (r.removeFromTop (28));
            r.removeFromTop (24);
            auto bottom = r.removeFromBottom (28);
            transcribe.setBounds (bottom.removeFromLeft (190));
            bottom.removeFromLeft (6);
            separate.setBounds (bottom.removeFromLeft (170));
            bottom.removeFromLeft (10);
            lane.setBounds (bottom.removeFromLeft (180));
            r.removeFromBottom (6);
            // the model and the language on a row of their own, wide enough for the longest name
            auto row = r.removeFromBottom (26);
            language.setBounds (row.removeFromRight (150));
            row.removeFromRight (6);
            model.setBounds (row);
            r.removeFromBottom (4);
            statusLabel.setBounds (r.removeFromBottom (20));
            r.removeFromBottom (4);
            list.setBounds (r);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            g.setColour (colours::textDim);
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (heading, getLocalBounds().reduced (10).withTrimmedTop (30).withHeight (22), juce::Justification::centredLeft);
        }

        static juce::StringArray languages()     { return { "auto", "en", "fr", "es", "de", "it", "pt", "nl", "ja", "zh", "ko", "ru", "ar", "hi" }; }
        static juce::StringArray languageNames() { return { "Any language", "English", "French", "Spanish", "German", "Italian", "Portuguese", "Dutch",
                                                            "Japanese", "Chinese", "Korean", "Russian", "Arabic", "Hindi" }; }

    private:
        Host host;
        juce::TextEditor searchBox;
        juce::ListBox list;
        juce::TextButton transcribe { "Transcribe Selected Clips" }, separate { "Separate Clip by Word" };
        juce::ToggleButton lane { "Transcription lane" };
        juce::ComboBox model, language;
        juce::Label statusLabel;
        std::vector<Row> rows;
        juce::String heading;

        int getNumRows() override       { return (int) rows.size(); }

        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            if (row < 0 || row >= (int) rows.size()) return;
            const auto& r = rows[(size_t) row];
            if (selected) g.fillAll (colours::accent.withAlpha (0.25f));
            g.setFont (juce::FontOptions (12.0f));
            g.setColour (colours::textDim);
            const auto when = host.formatTime ? host.formatTime (r.start) : juce::String (r.start, 3);
            g.drawText (when, 6, 0, 110, h, juce::Justification::centredLeft);
            g.drawText (r.where, 120, 0, 150, h, juce::Justification::centredLeft, true);
            g.setColour (colours::text);
            g.drawText (r.text, 276, 0, w - 282, h, juce::Justification::centredLeft, true);
        }

        void go (int row)               { if (row >= 0 && row < (int) rows.size() && host.jump) host.jump (rows[(size_t) row]); }
        void listBoxItemClicked (int row, const juce::MouseEvent&) override  { go (row); }
        void returnKeyPressed (int row) override                            { go (row); }

        void timerCallback() override
        {
            statusLabel.setText (host.status ? host.status() : juce::String(), juce::dontSendNotification);
            if (searchBox.getText().trim().isEmpty()) refresh();          // follows the selection
            lane.setToggleState (host.laneShown && host.laneShown(), juce::dontSendNotification);
        }
    };
}
