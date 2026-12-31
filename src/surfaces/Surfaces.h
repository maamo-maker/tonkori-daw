#pragma once

#include <JuceHeader.h>
#include "Surface.h"
#include "midi/MidiLearn.h"

/*  Build 56: the control surfaces set up on this Mac (Transport > Control Surfaces...): each a protocol (HUI,
    Mackie Control, Mackie Control Extender) on a MIDI input and output. They belong to the Mac, not to a session
    (the app's settings, "tkSurfaces"). The manager opens the ports, gives each surface the session, keeps a
    Mackie Control and its Extenders banking together (an Extender shows the eight strips after the one before it),
    and tells MIDI learn's input filter which inputs are surfaces', so the surfaces' messages never reach a
    track or a recording. */

namespace tonkori::surfaces
{
    struct Config
    {
        juce::String type = "mcu";     // "hui", "mcu", "mcu-xt"
        juce::String input, output;    // MIDI device names
        bool on = true;

        bool operator== (const Config& o) const { return type == o.type && input == o.input && output == o.output && on == o.on; }

        static juce::String typeName (const juce::String& t)
        {
            if (t == "hui") return "HUI";
            if (t == "mcu-xt") return "Mackie Control Extender";
            return "Mackie Control";
        }

        static std::vector<Config> listFromText (const juce::String& xmlText)
        {
            std::vector<Config> r;
            if (auto x = juce::parseXML (xmlText))
                for (auto* e : x->getChildWithTagNameIterator ("SURFACE"))
                {
                    Config c;
                    c.type = e->getStringAttribute ("type", "mcu");
                    c.input = e->getStringAttribute ("in");
                    c.output = e->getStringAttribute ("out");
                    c.on = e->getBoolAttribute ("on", true);
                    r.push_back (c);
                }
            return r;
        }

        static juce::String listToText (const std::vector<Config>& list)
        {
            juce::XmlElement x ("SURFACES");
            for (auto& c : list)
            {
                auto* e = x.createNewChildElement ("SURFACE");
                e->setAttribute ("type", c.type);
                e->setAttribute ("in", c.input);
                e->setAttribute ("out", c.output);
                e->setAttribute ("on", c.on);
            }
            return x.toString (juce::XmlElement::TextFormat().singleLine());
        }
    };

    class Manager : private juce::MidiInputCallback
    {
    public:
        /** Makes each surface's Host (sending set by the manager). */
        std::function<Surface::Host()> makeHost;

        ~Manager() override { close(); }

        /** Opens the surfaces that are on; the rest are closed. Returns a line per surface saying how it went. */
        juce::StringArray apply (const std::vector<Config>& configs, te::Edit* edit)
        {
            close();
            juce::StringArray report, ports;
            const auto ins = juce::MidiInput::getAvailableDevices();
            const auto outs = juce::MidiOutput::getAvailableDevices();
            int extenders = 0;
            for (auto& c : configs)
            {
                if (! c.on) { report.add (Config::typeName (c.type) + ": off"); continue; }
                auto e = std::make_unique<Entry>();
                e->config = c;
                for (auto& d : outs) if (d.name == c.output) e->out = juce::MidiOutput::openDevice (d.identifier);
                for (auto& d : ins) if (d.name == c.input) e->in = juce::MidiInput::openDevice (d.identifier, this);
                Surface::Host h = makeHost ? makeHost() : Surface::Host();
                auto* outPtr = e->out.get();
                h.send = [outPtr] (const juce::MidiMessage& m) { if (outPtr != nullptr) outPtr->sendMessageNow (m); };
                e->surface = std::make_unique<Surface> (makeProtocol (c.type), h);
                if (c.type == "mcu-xt") e->surface->setStripBase (8 * ++extenders);
                e->surface->setEdit (edit);
                if (e->in != nullptr) { e->in->start(); ports.add (c.input); }
                report.add (Config::typeName (c.type) + ": " + (e->in != nullptr ? "in " + c.input : "no input (" + (c.input.isEmpty() ? juce::String ("none chosen") : c.input + " not found") + ")")
                            + ", " + (e->out != nullptr ? "out " + c.output : "no output (" + (c.output.isEmpty() ? juce::String ("none chosen") : c.output + " not found") + ")"));
                entries.push_back (std::move (e));
            }
            // Mackie Control and its Extenders bank together
            for (auto& e : entries)
                e->surface->onOffsetChanged = [this, s = e->surface.get()] (int o)
                {
                    for (auto& other : entries) if (other->surface.get() != s) other->surface->followOffset (o);
                };
            // and do the same with their knobs (a HUI has a plug-in section of its own, and keeps to itself)
            int desks = 0;
            for (auto& e : entries) if (e->config.type != "hui") ++desks;
            for (auto& e : entries)
            {
                e->surface->setUnits (e->config.type == "hui" ? 1 : desks);
                e->surface->onKnobsChanged = [this, s = e->surface.get(), type = e->config.type] (const Knobs& k)
                {
                    if (type != "hui") for (auto& other : entries) if (other->surface.get() != s && other->config.type != "hui") other->surface->followKnobs (k);
                };
            }
            midictl::MidiLearn::setSurfacePorts (ports);
            for (auto& e : entries) e->surface->refresh (true);
            return report;
        }

        void close()
        {
            for (auto& e : entries) if (e->in != nullptr) e->in->stop();
            entries.clear();
            midictl::MidiLearn::setSurfacePorts ({});
        }

        void setEdit (te::Edit* edit)
        {
            for (auto& e : entries) { e->surface->setEdit (edit); e->surface->refresh (true); }
        }

        int size() const { return (int) entries.size(); }
        Surface* surface (int i) { return i >= 0 && i < (int) entries.size() ? entries[(size_t) i]->surface.get() : nullptr; }

    private:
        struct Entry
        {
            Config config;
            std::unique_ptr<juce::MidiInput> in;
            std::unique_ptr<juce::MidiOutput> out;
            std::unique_ptr<Surface> surface;
        };
        std::vector<std::unique_ptr<Entry>> entries;

        void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& m) override
        {
            for (auto& e : entries)
                if (e->in.get() == source) { e->surface->receive (m); return; }
        }
    };
}
