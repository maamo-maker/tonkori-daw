#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "Material.h"
#include "../engine/Power.h"

/*  Window > Power: where the session's processing goes, and the levers for it.
    Buffer mode (Tracking / Mixing), whether TotalMix FX carries the monitoring, the Mac's cores,
    the 64-bit engine, read-ahead; then every track by CPU, with its heaviest plug-in and Freeze. */

namespace tonkori::ui
{
    class PowerPanel : public juce::Component, private juce::Timer
    {
    public:
        struct Host
        {
            std::function<te::Edit*()> edit;
            std::function<bool()> monitoringInInterface;      // TotalMix FX answering, monitoring armed tracks
            std::function<void (bool mixing)> setBufferMode;
            std::function<void (te::AudioTrack&, bool)> setFrozen;
        };

        PowerPanel (te::Engine& e, juce::PropertiesFile& p, Host h) : engine (e), props (p), host (std::move (h))
        {
            for (auto* b : { &tracking, &mixing })
            {
                b->setClickingTogglesState (false);
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (b);
            }
            tracking.setComponentID ("power.tracking");
            mixing.setComponentID ("power.mixing");
            tracking.onClick = [this] { if (host.setBufferMode) host.setBufferMode (false); };
            mixing.onClick = [this] { if (host.setBufferMode) host.setBufferMode (true); };
            setSize (560, 460);
            refresh();
            startTimerHz (4);
        }

        void paint (juce::Graphics& g) override
        {
            material::fill (g, *this, getLocalBounds(), colours::panel, colours::schemeName);
            auto r = getLocalBounds().reduced (16, 12);
            g.setColour (colours::text);
            g.setFont (fontMedium (15.0f));
            g.drawText ("Power", r.removeFromTop (22), juce::Justification::centredLeft);
            r.removeFromTop (4);
            g.setFont (font (12.5f));
            g.setColour (colours::textDim);
            g.drawText (bufferLine, r.removeFromTop (18), juce::Justification::centredLeft);
            r.removeFromTop (34);                                                     // the two buttons
            g.setColour (colours::text);
            g.drawFittedText (monitorLine, r.removeFromTop (34), juce::Justification::topLeft, 2);
            g.setColour (colours::textDim);
            g.setFont (mono (11.5f));
            g.drawFittedText (systemLine, r.removeFromTop (34), juce::Justification::topLeft, 2);
            r.removeFromTop (6);

            // tracks by CPU
            g.setColour (colours::lineStrong);
            g.drawHorizontalLine (r.getY(), (float) r.getX(), (float) r.getRight());
            g.setFont (font (11.5f, true));
            g.setColour (colours::textDim);
            auto head = r.removeFromTop (22).withTrimmedTop (4);
            g.drawText ("Track", head.removeFromLeft (170), juce::Justification::centredLeft);
            g.drawText ("CPU", head.removeFromLeft (64), juce::Justification::centredRight);
            head.removeFromLeft (12);
            g.drawText ("Heaviest plug-in", head, juce::Justification::centredLeft);
            const int rowH = textRoom (22);
            g.setFont (font (12.5f));
            for (size_t i = 0; i < rows.size() && r.getHeight() >= rowH; ++i)
            {
                auto row = r.removeFromTop (rowH);
                const auto& rw = rows[i];
                g.setColour (rw.frozen ? colours::textFaint : colours::text);
                g.drawText (rw.name + (rw.frozen ? "  (frozen)" : ""), row.removeFromLeft (170), juce::Justification::centredLeft, true);
                g.setColour (rw.cpu > 0.25 ? colours::record : (rw.cpu > 0.10 ? colours::warn : colours::text));
                g.setFont (mono (12.0f));
                g.drawText (rw.frozen ? juce::String ("-") : power::percent (rw.cpu), row.removeFromLeft (64), juce::Justification::centredRight);
                g.setFont (font (12.5f));
                row.removeFromLeft (12);
                row.removeFromRight (80);                                             // Freeze button
                g.setColour (colours::textDim);
                g.drawText (rw.heaviest, row, juce::Justification::centredLeft, true);
            }
            if (rows.empty())
            {
                g.setColour (colours::textDim);
                g.drawText ("No tracks", r.removeFromTop (rowH), juce::Justification::centredLeft);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16, 12);
            r.removeFromTop (22 + 4 + 18);
            auto buttons = r.removeFromTop (28);
            tracking.setBounds (buttons.removeFromLeft (230));
            buttons.removeFromLeft (8);
            mixing.setBounds (buttons.removeFromLeft (230));
            layoutRows();
        }

    private:
        te::Engine& engine;
        juce::PropertiesFile& props;
        Host host;
        juce::TextButton tracking, mixing;
        juce::String monitorLine, systemLine, bufferLine = "Buffer";
        static constexpr int tableTop = 12 + 22 + 4 + 18 + 34 + 34 + 34 + 6 + 22;     // the rows start here (as paint lays out)

        struct Row { te::EditItemID id; juce::String name, heaviest; double cpu = 0; bool frozen = false; };
        std::vector<Row> rows;
        juce::OwnedArray<juce::TextButton> freezeButtons;

        void layoutRows()
        {
            const int rowH = textRoom (22);
            int y = tableTop;
            for (size_t i = 0; i < (size_t) freezeButtons.size(); ++i)
            {
                auto* b = freezeButtons[(int) i];
                b->setBounds (getWidth() - 16 - 76, y + 2, 76, rowH - 4);
                b->setVisible (y + rowH <= getHeight() - 8);
                y += rowH;
            }
        }

        void timerCallback() override { refresh(); }

    public:
        /** Whether the pointer is on a Freeze button, or pressing one: asked of the pointer and not of the button, which JUCE
            leaves "down" after a click made without a mouse (VoiceOver, the robot). Self-test group 209 puts its own here. */
        std::function<bool()> pointerOnButton = [this]
        {
            for (auto* b : freezeButtons) if (b->isMouseOverOrDragging()) return true;
            return false;
        };

        /** Reads the session again: four times a second while the window is open (and from self-test group 209). */
        void refresh()
        {
            const auto b = power::buffersFor (engine, props);
            const int now = power::currentBuffer (engine);
            auto* d = power::device (engine);
            const double rate = d != nullptr ? d->getCurrentSampleRate() : 48000.0;
            auto label = [rate] (const char* what, int n) { return juce::String (what) + "  " + juce::String (n) + "  (" + juce::String (power::latencyMs (n, rate), 1) + " ms)"; };
            bufferLine = "Buffer: now " + juce::String (now) + " samples (" + juce::String (power::latencyMs (now, rate), 1) + " ms each way)";
            tracking.setButtonText (label ("Tracking", b.tracking));
            mixing.setButtonText (label ("Mixing", b.mixing));
            tracking.setToggleState (now == b.tracking, juce::dontSendNotification);
            mixing.setToggleState (now == b.mixing && b.mixing != b.tracking, juce::dontSendNotification);
            tracking.setTooltip ("Lowest latency: for playing through Tonkori's monitoring and plug-ins");
            mixing.setTooltip ("Most plug-ins: the Mac has the longest time per block. With monitoring in TotalMix FX, safe while recording too");

            const bool hw = host.monitoringInInterface && host.monitoringInInterface();
            monitorLine = hw ? "Monitoring is in the interface (TotalMix FX): armed tracks are heard without the DAW's latency, so the Mixing buffer is safe while recording."
                             : "Monitoring goes through Tonkori: record at the Tracking buffer, mix at the Mixing buffer. (With Window > RME TotalMix FX monitoring on, you can record at the Mixing buffer.)";
            const float load = engine.getDeviceManager().deviceManager.getCpuUsage();
            systemLine = "Audio load " + juce::String (juce::roundToInt (load * 100.0f)) + " %   " + juce::String (juce::SystemStats::getNumCpus()) + " cores on audio, real-time workgroup   "
                       + "64-bit engine   read-ahead " + juce::String (juce::roundToInt (power::readAheadSeconds (engine))) + " s per file";

            std::vector<Row> next;
            if (auto* edit = host.edit ? host.edit() : nullptr)
                for (auto* t : te::getAudioTracks (*edit))
                {
                    Row r { t->itemID, t->getName(), {}, power::cpuOf (*t), power::isFrozen (*t) };
                    if (auto* p = power::heaviest (*t)) r.heaviest = p->getName() + (r.frozen ? juce::String() : "  " + power::percent (power::cpuOf (*p)));
                    next.push_back (r);
                }
            // The heaviest first. While the pointer is on a Freeze button the rows keep their places, so the one you press is
            // the one you read; a track that has come since goes to the end.
            const auto placeBefore = [this] (const Row& r)
            {
                for (size_t i = 0; i < rows.size(); ++i) if (rows[i].id == r.id) return i;
                return rows.size();
            };
            if (pointerOnButton()) std::stable_sort (next.begin(), next.end(), [&] (const Row& a, const Row& b) { return placeBefore (a) < placeBefore (b); });
            else                   std::stable_sort (next.begin(), next.end(), [] (const Row& a, const Row& b) { return a.cpu > b.cpu; });

            bool sameTracks = next.size() == rows.size();
            for (size_t i = 0; sameTracks && i < next.size(); ++i) sameTracks = next[i].id == rows[i].id;
            rows = std::move (next);
            if (! sameTracks)
            {
                // each track keeps its own button wherever its row goes: a click on its way to one is never lost
                std::vector<std::unique_ptr<juce::TextButton>> had;
                while (! freezeButtons.isEmpty()) had.emplace_back (freezeButtons.removeAndReturn (freezeButtons.size() - 1));
                for (auto& r : rows)
                {
                    const auto mine = std::find_if (had.begin(), had.end(), [&r] (const auto& h) { return h != nullptr && h->getProperties()["track"].toString() == r.id.toString(); });
                    if (mine != had.end()) { freezeButtons.add (mine->release()); continue; }
                    auto* b = freezeButtons.add (new juce::TextButton());
                    b->setWantsKeyboardFocus (false);
                    b->setComponentID ("power.freeze");
                    b->getProperties().set ("track", r.id.toString());
                    const auto id = r.id;
                    b->onClick = [this, id]
                    {
                        if (auto* edit = host.edit ? host.edit() : nullptr)
                            if (auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (*edit, id)); t != nullptr && host.setFrozen)
                                host.setFrozen (*t, ! power::isFrozen (*t));
                    };
                    addAndMakeVisible (b);
                }
                layoutRows();
            }
            for (size_t i = 0; i < rows.size(); ++i)
                if (auto* b = freezeButtons[(int) i])
                {
                    b->setButtonText (rows[i].frozen ? "Unfreeze" : "Freeze");
                    b->setTooltip (rows[i].frozen ? "Switch its plug-ins back on" : "Render its plug-ins once and switch them off (fader, pan and sends stay live)");
                }
            repaint();
        }
    };
}
