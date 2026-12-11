#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../engine/MultiExport.h"

/*  File > Export > Export Mix in Several Formats: a row per file (format, resolution or bit rate, sample rate),
    the dither for the 16 and 24-bit ones, the range, then Export. The mix is rendered once for all of them. */

namespace tonkori::ui
{
    class MultiExportDialog : public juce::Component
    {
    public:
        struct Choice
        {
            std::vector<multiexport::Target> targets;
            int ditherIndex = 1;
            bool timeSelection = false;
        };

        MultiExportDialog (std::vector<multiexport::Target> initial, int sessionRate, int ditherIndex, bool hasRange, std::function<void (Choice)> onExport)
            : renderRate (sessionRate), exportFn (std::move (onExport))
        {
            setComponentID ("multiexport.panel");
            for (auto& f : codec::formats()) if (codec::available (f.kind)) kinds.push_back (f.kind);
            intro.setText ("The mix is rendered once, through the master bus, and every file below is made from that render: "
                           "converted to its rate, dithered to its word length, written with its title and the session's description.",
                           juce::dontSendNotification);
            intro.setFont (font (12.0f));
            intro.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (intro);
            add.setButtonText ("+ Add a format");
            add.onClick = [this] { addRow ({ codec::Kind::wav, 24, 0, 0 }); layoutAndResize(); };
            addAndMakeVisible (add);
            dither.addItemList (tonkori::dither::shapeNames(), 1);
            dither.setSelectedItemIndex (juce::jlimit (0, 5, ditherIndex), juce::dontSendNotification);
            range.addItemList (hasRange ? juce::StringArray { "Time selection", "Whole session" } : juce::StringArray { "Whole session" }, 1);
            range.setSelectedItemIndex (0, juce::dontSendNotification);
            for (auto* l : { &ditherL, &rangeL })
            {
                l->setFont (font (12.0f));
                l->setColour (juce::Label::textColourId, colours::textDim);
                addAndMakeVisible (*l);
            }
            ditherL.setText ("Dither (16 and 24-bit)", juce::dontSendNotification);
            rangeL.setText ("Range", juce::dontSendNotification);
            addAndMakeVisible (dither);
            addAndMakeVisible (range);
            hasSelection = hasRange;
            exportB.setButtonText ("Export...");
            exportB.onClick = [this] { confirm(); };
            cancel.setButtonText ("Cancel");
            cancel.onClick = [this] { close (0); };
            addAndMakeVisible (exportB);
            addAndMakeVisible (cancel);
            for (auto& t : initial) addRow (t);
            if (rows.isEmpty()) for (auto& t : multiexport::defaults()) addRow (t);
            layoutAndResize();
        }

        /** What will be written, as the rows stand. */
        std::vector<multiexport::Target> targets() const
        {
            std::vector<multiexport::Target> out;
            for (auto* r : rows) out.push_back (r->target());
            return out;
        }

        /** For the robot: replace the rows. */
        void setTargets (const std::vector<multiexport::Target>& ts)
        {
            rows.clear();
            for (auto& t : ts) addRow (t);
            layoutAndResize();
        }

        void confirm()
        {
            Choice c;
            c.targets = targets();
            c.ditherIndex = dither.getSelectedItemIndex();
            c.timeSelection = hasSelection && range.getSelectedItemIndex() == 0;
            auto fn = exportFn;
            close (1);
            if (fn && ! c.targets.empty()) fn (c);
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16, 14);
            intro.setBounds (r.removeFromTop (36));
            r.removeFromTop (8);
            for (auto* row : rows) row->setBounds (r.removeFromTop (28)), r.removeFromTop (4);
            add.setBounds (r.removeFromTop (26).removeFromLeft (140));
            r.removeFromTop (12);
            auto d = r.removeFromTop (26);
            ditherL.setBounds (d.removeFromLeft (150));
            dither.setBounds (d.removeFromLeft (230));
            r.removeFromTop (6);
            auto g = r.removeFromTop (26);
            rangeL.setBounds (g.removeFromLeft (150));
            range.setBounds (g.removeFromLeft (230));
            auto b = getLocalBounds().reduced (16, 14).removeFromBottom (28);
            exportB.setBounds (b.removeFromRight (110));
            b.removeFromRight (8);
            cancel.setBounds (b.removeFromRight (90));
        }

    private:
        struct Row : public juce::Component
        {
            Row (MultiExportDialog& o, const multiexport::Target& t) : owner (o)
            {
                for (size_t i = 0; i < o.kinds.size(); ++i) format.addItem (codec::formatFor (o.kinds[i]).name, (int) i + 1);
                int fi = 0;
                for (size_t i = 0; i < o.kinds.size(); ++i) if (o.kinds[i] == t.kind) fi = (int) i;
                format.setSelectedItemIndex (fi, juce::dontSendNotification);
                format.onChange = [this] { fillQuality (0, 0); };
                remove.setButtonText (juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93")));
                remove.setTooltip ("Remove this format");
                remove.onClick = [this] { auto& ow = owner; juce::MessageManager::callAsync ([&ow, sp = juce::Component::SafePointer<Row> (this)] { if (sp != nullptr) { ow.rows.removeObject (sp.getComponent()); ow.layoutAndResize(); } }); };
                for (auto* c : { &format, &quality, &rate }) addAndMakeVisible (*c);
                addAndMakeVisible (remove);
                fillQuality (t.bits, t.kbps);
                static const int rates[] { 0, 44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000 };
                for (int i = 0; i < 9; ++i) rate.addItem (rates[i] == 0 ? "Session rate (" + multiexport::rateName (o.renderRate) + ")" : multiexport::rateName (rates[i]), i + 1);
                int ri = 0;
                for (int i = 0; i < 9; ++i) if (rates[i] == t.rate) ri = i;
                rate.setSelectedItemIndex (ri, juce::dontSendNotification);
            }

            codec::Kind kind() const { return owner.kinds[(size_t) juce::jlimit (0, (int) owner.kinds.size() - 1, format.getSelectedItemIndex())]; }

            void fillQuality (int bits, int kbps)
            {
                const auto& f = codec::formatFor (kind());
                quality.clear (juce::dontSendNotification);
                values.clear();
                if (f.lossy) for (int k : f.bitRates) { quality.addItem (juce::String (k) + " kb/s", quality.getNumItems() + 1); values.push_back (k); }
                else for (int b : f.resolutions) { quality.addItem (codec::resolutionName (b), quality.getNumItems() + 1); values.push_back (b); }
                int qi = 0;
                for (size_t i = 0; i < values.size(); ++i) if (values[i] == (f.lossy ? kbps : bits)) qi = (int) i;
                if (! f.lossy && bits == 0) for (size_t i = 0; i < values.size(); ++i) if (values[i] == 24) qi = (int) i;
                quality.setSelectedItemIndex (qi, juce::dontSendNotification);
            }

            multiexport::Target target() const
            {
                static const int rates[] { 0, 44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000 };
                multiexport::Target t;
                t.kind = kind();
                const int v = values.empty() ? 0 : values[(size_t) juce::jlimit (0, (int) values.size() - 1, quality.getSelectedItemIndex())];
                if (codec::formatFor (t.kind).lossy) t.kbps = v; else t.bits = v;
                t.rate = rates[juce::jlimit (0, 8, rate.getSelectedItemIndex())];
                return t;
            }

            void resized() override
            {
                auto r = getLocalBounds();
                remove.setBounds (r.removeFromRight (28));
                r.removeFromRight (6);
                format.setBounds (r.removeFromLeft (r.getWidth() * 4 / 10));
                r.removeFromLeft (6);
                quality.setBounds (r.removeFromLeft (r.getWidth() / 2 - 3));
                r.removeFromLeft (6);
                rate.setBounds (r);
            }

            MultiExportDialog& owner;
            juce::ComboBox format, quality, rate;
            juce::TextButton remove;
            std::vector<int> values;
        };

        void addRow (const multiexport::Target& t) { addAndMakeVisible (rows.add (new Row (*this, t))); }

        void layoutAndResize()
        {
            setSize (620, 16 + 36 + 8 + rows.size() * 32 + 26 + 12 + 26 + 6 + 26 + 20 + 28 + 14);
            resized();
        }

        void close (int result)
        {
            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->exitModalState (result);
        }

        int renderRate;
        std::function<void (Choice)> exportFn;
        std::vector<codec::Kind> kinds;
        juce::OwnedArray<Row> rows;
        juce::Label intro, ditherL, rangeL;
        juce::TextButton add, exportB, cancel;
        juce::ComboBox dither, range;
        bool hasSelection = false;
    };

    inline void showMultiExportDialog (std::vector<multiexport::Target> initial, int sessionRate, int ditherIndex, bool hasRange,
                                       std::function<void (MultiExportDialog::Choice)> onExport)
    {
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (new MultiExportDialog (std::move (initial), sessionRate, ditherIndex, hasRange, std::move (onExport)));
        o.dialogTitle = "Export Mix in Several Formats";
        o.dialogBackgroundColour = colours::panel;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }
}
