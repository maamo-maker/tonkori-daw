#pragma once

#include <JuceHeader.h>
#include "Routing.h"
#include "Timecode.h"
#include "../fx/FxCore.h"

namespace te = tracktion;

/*  Session templates (brief section 6): File > New Session offers these beside an empty session
    and the templates you saved yourself. Each sets up tracks, buses and routing, sends to
    reverb and delay returns, processors with their presets, markers, colors, tempo, timecode
    and the meters' reference level. Inputs are mapped in order to the interface's inputs
    (MADI 1 to 64 on the MADIface) where those exist. */

namespace tonkori::templates
{
    struct Insert { const char* id; const char* preset; };
    struct Send { const char* bus; float db; };

    struct Track
    {
        const char* name;
        int colour;                            // slot in the track palette
        const char* output = nullptr;          // a bus by name; null: the master
        int input = 0;                         // the interface's input, from 1; 0: none
        std::vector<Insert> inserts {};
        std::vector<Send> sends {};
    };

    struct Bus { const char* name; int colour; std::vector<Insert> inserts {}; const char* output = nullptr; bool isReturn = false; };
    struct Marker { double seconds; const char* name; };

    struct Template
    {
        const char* name;
        const char* blurb;
        double bpm = 120.0;
        int tcRate = tc::r24;
        double tcStart = 0.0;                  // seconds since midnight at session time 0
        float meterReference = -18.0f;         // dBFS that reads 0 VU
        std::vector<Bus> buses;                // made first, so tracks can be routed to them
        std::vector<Track> tracks;
        std::vector<Insert> master;
        std::vector<Marker> markers;
    };

    inline const juce::Identifier meterReferenceId ("tkMeterReference");

    inline const std::vector<Template>& all()
    {
        static const std::vector<Template> t {
            { "Film Scoring",
              "Picture at 01:00:00:00 (24 fps), stems by section into a print bus, a click, reels marked; meters on the film reference (-20 dBFS)",
              120.0, tc::r24, 3600.0, -20.0f,
              { { "Reverb", 3, { { "fx.space", nullptr } }, nullptr, true }, { "Strings Stem", 0 }, { "Brass Stem", 1 }, { "Woodwinds Stem", 2 },
                { "Percussion Stem", 4 }, { "Keys and Harp Stem", 5 }, { "Synths Stem", 6 }, { "Choir Stem", 7 } },
              { { "Click", 9 }, { "Production Audio (reference)", 8 }, { "Temp Score", 8 },
                { "Violins I", 0, "Strings Stem", 0, {}, { { "Reverb", -14 } } }, { "Violins II", 0, "Strings Stem", 0, {}, { { "Reverb", -14 } } },
                { "Violas", 0, "Strings Stem", 0, {}, { { "Reverb", -14 } } }, { "Celli", 0, "Strings Stem", 0, {}, { { "Reverb", -16 } } },
                { "Basses", 0, "Strings Stem", 0, {}, { { "Reverb", -18 } } },
                { "Horns", 1, "Brass Stem", 0, {}, { { "Reverb", -12 } } }, { "Trumpets", 1, "Brass Stem", 0, {}, { { "Reverb", -12 } } },
                { "Low Brass", 1, "Brass Stem", 0, {}, { { "Reverb", -14 } } },
                { "Flutes", 2, "Woodwinds Stem", 0, {}, { { "Reverb", -12 } } }, { "Reeds", 2, "Woodwinds Stem", 0, {}, { { "Reverb", -12 } } },
                { "Timpani", 4, "Percussion Stem", 0, {}, { { "Reverb", -14 } } }, { "Percussion", 4, "Percussion Stem", 0, {}, { { "Reverb", -14 } } },
                { "Harp", 5, "Keys and Harp Stem", 0, {}, { { "Reverb", -12 } } }, { "Piano and Celeste", 5, "Keys and Harp Stem", 0, {}, { { "Reverb", -14 } } },
                { "Synths", 6, "Synths Stem" }, { "Pads", 6, "Synths Stem" }, { "Choir", 7, "Choir Stem", 0, {}, { { "Reverb", -12 } } } },
              { { "dyn.limiter", "Broadcast Ceiling -2 dBTP" } },
              { { 0.0, "1M1" }, { 60.0, "1M2" }, { 120.0, "1M3" }, { 300.0, "Reel 2: 2M1" } } },

            { "Recording Session",
              "Twenty-four inputs on the interface's first twenty-four, grouped and colored by family; two headphone mixes on outputs 2 and 3, and a reverb for the singer",
              120.0, tc::r30, 0.0, -18.0f,
              { { "Vocal Reverb", 3, { { "fx.space", nullptr } }, nullptr, true }, { "Cue 1", 9, {}, "@out:1", true }, { "Cue 2", 9, {}, "@out:2", true },
                { "Drums", 4 }, { "Bass", 1 }, { "Guitars", 2 }, { "Keys", 5 }, { "Vocals", 7 } },
              { { "Kick In", 4, "Drums", 1, {}, { { "Cue 1", 0 }, { "Cue 2", 0 } } }, { "Kick Out", 4, "Drums", 2, {}, { { "Cue 1", 0 }, { "Cue 2", 0 } } },
                { "Snare Top", 4, "Drums", 3, {}, { { "Cue 1", 0 }, { "Cue 2", 0 } } }, { "Snare Bottom", 4, "Drums", 4, {}, { { "Cue 1", -6 }, { "Cue 2", -6 } } },
                { "Hi-Hat", 4, "Drums", 5, {}, { { "Cue 1", -6 }, { "Cue 2", -6 } } }, { "Tom 1", 4, "Drums", 6, {}, { { "Cue 1", -3 }, { "Cue 2", -3 } } },
                { "Tom 2", 4, "Drums", 7, {}, { { "Cue 1", -3 }, { "Cue 2", -3 } } }, { "Floor Tom", 4, "Drums", 8, {}, { { "Cue 1", -3 }, { "Cue 2", -3 } } },
                { "Overhead L", 4, "Drums", 9, {}, { { "Cue 1", 0 }, { "Cue 2", 0 } } }, { "Overhead R", 4, "Drums", 10, {}, { { "Cue 1", 0 }, { "Cue 2", 0 } } },
                { "Room L", 4, "Drums", 11, {}, { { "Cue 1", -6 }, { "Cue 2", -6 } } }, { "Room R", 4, "Drums", 12, {}, { { "Cue 1", -6 }, { "Cue 2", -6 } } },
                { "Bass DI", 1, "Bass", 13, {}, { { "Cue 1", 0 }, { "Cue 2", 0 } } }, { "Bass Amp", 1, "Bass", 14, {}, { { "Cue 1", 0 }, { "Cue 2", 0 } } },
                { "Guitar 1", 2, "Guitars", 15, {}, { { "Cue 1", -3 }, { "Cue 2", -3 } } }, { "Guitar 2", 2, "Guitars", 16, {}, { { "Cue 1", -3 }, { "Cue 2", -3 } } },
                { "Acoustic", 2, "Guitars", 17, {}, { { "Cue 1", -3 }, { "Cue 2", -3 } } },
                { "Keys L", 5, "Keys", 18, {}, { { "Cue 1", -3 }, { "Cue 2", -3 } } }, { "Keys R", 5, "Keys", 19, {}, { { "Cue 1", -3 }, { "Cue 2", -3 } } },
                { "Lead Vocal", 7, "Vocals", 20, {}, { { "Vocal Reverb", -12 }, { "Cue 1", 0 }, { "Cue 2", 0 } } },
                { "Backing Vocal 1", 7, "Vocals", 21, {}, { { "Vocal Reverb", -14 }, { "Cue 1", -4 }, { "Cue 2", -4 } } },
                { "Backing Vocal 2", 7, "Vocals", 22, {}, { { "Vocal Reverb", -14 }, { "Cue 1", -4 }, { "Cue 2", -4 } } },
                { "Talkback", 9, nullptr, 23, {}, { { "Cue 1", 0 }, { "Cue 2", 0 } } }, { "Spare", 8, nullptr, 24 } },
              {}, { { 0.0, "Count-in" }, { 2.0, "Take 1" } } },

            { "Editing Session",
              "Source and destination, as Pyramix edits: two source tracks for the takes and two destination tracks for the master, in that order",
              120.0, tc::r25, 0.0, -18.0f,
              {},
              { { "Destination L", 0 }, { "Destination R", 0 }, { "Source L", 5 }, { "Source R", 5 } },
              {}, { { 0.0, "Destination In" } } },

            { "Sound Design",
              "Layers by kind (ambience, Foley, hard effects, design, whooshes, sub) into effect stems, with a space, an echo and a tape echo on returns",
              120.0, tc::r24, 3600.0, -20.0f,
              { { "Space", 3, { { "fx.space", nullptr } }, nullptr, true }, { "Echo", 6, { { "fx.echo", "Wide and Dark" } }, nullptr, true },
                { "Tape Echo", 6, { { "fx.echo", "Worn Warm Tape" } }, nullptr, true },
                { "Ambience Stem", 2 }, { "Foley Stem", 1 }, { "Effects Stem", 4 }, { "Design Stem", 6 } },
              { { "Ambience 1", 2, "Ambience Stem", 0, {}, { { "Space", -18 } } }, { "Ambience 2", 2, "Ambience Stem", 0, {}, { { "Space", -18 } } },
                { "Foley Feet", 1, "Foley Stem", 0, {}, { { "Space", -20 } } }, { "Foley Props", 1, "Foley Stem", 0, {}, { { "Space", -20 } } },
                { "Hard Effects 1", 4, "Effects Stem", 0, {}, { { "Space", -16 } } }, { "Hard Effects 2", 4, "Effects Stem", 0, {}, { { "Space", -16 } } },
                { "Design 1", 6, "Design Stem", 0, { { "master.exciter", "Light Tape Sheen" } }, { { "Echo", -14 } } },
                { "Design 2", 6, "Design Stem", 0, {}, { { "Tape Echo", -12 } } },
                { "Whooshes", 6, "Design Stem", 0, {}, { { "Space", -12 }, { "Echo", -16 } } },
                { "Sub", 9, "Effects Stem", 0, { { "strip.desk", nullptr } } } },
              { { "dyn.limiter", "Bus Safety Net" } }, { { 0.0, "Scene 1" } } },

            { "Symphonic Orchestra Recording",
              "Decca tree, outriggers, spots by section and the hall, each on its input, into stems by pickup; meters on the classical reference (-20 dBFS)",
              120.0, tc::r25, 0.0, -20.0f,
              { { "Tree", 0 }, { "Outriggers", 0 }, { "Spots: Strings", 1 }, { "Spots: Winds", 2 }, { "Spots: Brass and Percussion", 4 }, { "Hall", 3 } },
              { { "Tree L", 0, "Tree", 1 }, { "Tree C", 0, "Tree", 2 }, { "Tree R", 0, "Tree", 3 },
                { "Outrigger L", 0, "Outriggers", 4 }, { "Outrigger R", 0, "Outriggers", 5 },
                { "Violins I", 1, "Spots: Strings", 6 }, { "Violins II", 1, "Spots: Strings", 7 }, { "Violas", 1, "Spots: Strings", 8 },
                { "Celli", 1, "Spots: Strings", 9 }, { "Basses", 1, "Spots: Strings", 10 },
                { "Flutes", 2, "Spots: Winds", 11 }, { "Oboes", 2, "Spots: Winds", 12 }, { "Clarinets", 2, "Spots: Winds", 13 }, { "Bassoons", 2, "Spots: Winds", 14 },
                { "Horns", 4, "Spots: Brass and Percussion", 15 }, { "Trumpets", 4, "Spots: Brass and Percussion", 16 },
                { "Trombones and Tuba", 4, "Spots: Brass and Percussion", 17 }, { "Timpani", 4, "Spots: Brass and Percussion", 18 },
                { "Percussion", 4, "Spots: Brass and Percussion", 19 }, { "Harp", 5, "Spots: Strings", 20 }, { "Celeste and Piano", 5, "Spots: Winds", 21 },
                { "Soloist", 7, nullptr, 22 }, { "Hall L", 3, "Hall", 23 }, { "Hall R", 3, "Hall", 24 } },
              {}, { { 0.0, "Movement I" } } },

            { "Podcast / Dialogue",
              "Host, guests and a remote voice, each on a cleaned-up console channel, music and effects beneath; the master limited for streaming (-1 dBTP)",
              120.0, tc::r30, 0.0, -18.0f,
              { { "Voices", 7, { { "dyn.compressor", "Glue the Bus 2 dB" } } }, { "Music and Effects", 5 } },
              { { "Host", 7, "Voices", 1, { { "strip.desk", "Desk Dialogue Clean-Up" } } }, { "Guest 1", 7, "Voices", 2, { { "strip.desk", "Desk Dialogue Clean-Up" } } },
                { "Guest 2", 7, "Voices", 3, { { "strip.desk", "Desk Dialogue Clean-Up" } } }, { "Remote Guest", 7, "Voices", 0, { { "strip.desk", "Desk Dialogue Clean-Up" } } },
                { "Music", 5, "Music and Effects" }, { "Effects", 5, "Music and Effects" } },
              { { "dyn.limiter", "Streaming Ceiling -1 dBTP" } },
              { { 0.0, "Intro" }, { 30.0, "Interview" }, { 1800.0, "Outro" } } },

            { "Mixing",
              "Groups by family into buses, a room, a hall and an echo on returns, and a gentle bus chain on the master",
              120.0, tc::r30, 0.0, -18.0f,
              { { "Room", 3, { { "fx.reverb", nullptr } }, nullptr, true }, { "Hall", 3, { { "fx.space", nullptr } }, nullptr, true },
                { "Echo", 6, { { "fx.echo", "Quarter Notes" } }, nullptr, true },
                { "Drums", 4, { { "dyn.bridge", "Thick Drum Bus" } } }, { "Bass", 1 }, { "Guitars", 2 }, { "Keys", 5 }, { "Vocals", 7, { { "dyn.opto", "Set and Forget Vocal" } } } },
              { { "Kick", 4, "Drums", 0, { { "strip.desk", "Desk Kick" } }, { { "Room", -20 } } }, { "Snare", 4, "Drums", 0, { { "strip.desk", "Desk Snare" } }, { { "Room", -12 } } },
                { "Toms", 4, "Drums", 0, { { "strip.desk", "Gated Toms" } }, { { "Room", -14 } } }, { "Overheads", 4, "Drums", 0, {}, { { "Room", -18 } } },
                { "Bass", 1, "Bass", 0, { { "strip.desk", "Desk Bass" } } }, { "Guitar L", 2, "Guitars", 0, {}, { { "Hall", -18 } } }, { "Guitar R", 2, "Guitars", 0, {}, { { "Hall", -18 } } },
                { "Keys", 5, "Keys", 0, {}, { { "Hall", -16 } } }, { "Lead Vocal", 7, "Vocals", 0, { { "strip.desk", "Desk Vocal" } }, { { "Hall", -14 }, { "Echo", -18 } } },
                { "Backing Vocals", 7, "Vocals", 0, {}, { { "Hall", -12 } } } },
              { { "dyn.valve", "Slow Breathing Bus" }, { "dyn.limiter", "Bus Safety Net" } },
              { { 0.0, "Intro" }, { 16.0, "Verse 1" }, { 48.0, "Chorus" } } },

            { "Mastering",
              "The master on one track with references beside it (routed past the chain); passive EQ, multiband, imager and a true-peak limiter on the master",
              120.0, tc::r30, 0.0, -14.0f,
              { { "References", 8, {}, "@out:0" } },
              { { "Master", 0 }, { "Reference 1", 8, "References" }, { "Reference 2", 8, "References" } },
              { { "eq.passive", nullptr }, { "master.multiband", "Gentle Four Band" }, { "master.imager", "Mono Lows 120 Hz" }, { "dyn.limiter", "Streaming Ceiling -1 dBTP" } },
              { { 0.0, "Track 1" } } },
        };
        return t;
    }

    namespace detail
    {
        inline void insert (te::Edit& e, te::PluginList& list, const Insert& in, int at)
        {
            auto proc = tonkori::fx::create (in.id);
            if (proc == nullptr) return;
            juce::PluginDescription d;
            proc->fillInPluginDescription (d);
            auto p = e.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
            if (p == nullptr) return;
            list.insertPlugin (p, at, nullptr);
            if (in.preset == nullptr) return;
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p.get()))
                if (auto* fx = dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()))
                    for (auto& pr : fx->factoryPresets())
                        if (pr.answersTo (in.preset)) { fx->applyFactoryPreset (pr); ext->flushPluginStateToValueTree(); break; }
        }

        inline int beforeFader (te::AudioTrack& t)
        {
            const auto all = t.pluginList.getPlugins();
            for (int i = 0; i < all.size(); ++i) if (dynamic_cast<te::VolumeAndPanPlugin*> (all[i].get()) != nullptr) return i;
            return -1;
        }

        inline void colour (te::Track& t, int slot, const std::function<juce::Colour (int)>& palette)
        {
            if (palette) t.setColour (palette (slot));
            t.state.setProperty ("tkColourSlot", slot, nullptr);
        }
    }

    /** Builds a template into an empty session. palette gives a track colour for a slot (the UI's). */
    inline void build (te::Edit& e, const Template& tp, const std::function<juce::Colour (int)>& palette = {})
    {
        e.tempoSequence.getTempo (0)->setBpm (tp.bpm);
        tc::setRate (e, tp.tcRate, nullptr);
        tc::setStart (e, tp.tcStart, nullptr);
        e.state.setProperty (meterReferenceId, tp.meterReference, nullptr);

        // the empty session's own tracks go: the template places its own
        for (auto* t : te::getAudioTracks (e)) e.deleteTrack (t);

        std::map<juce::String, te::AudioTrack*> busByName;
        std::vector<std::pair<te::AudioTrack*, const char*>> busOutputs;
        auto addTrack = [&e] (const char* name)
        {
            auto t = e.insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAudioTracks (e).getLast()), nullptr);
            if (t != nullptr) t->setName (name);
            return t.get();
        };

        // tracks first (they stand on the left in the mixer), buses after them
        std::vector<std::pair<te::AudioTrack*, const Track*>> made;
        for (auto& spec : tp.tracks)
            if (auto* t = addTrack (spec.name)) { detail::colour (*t, spec.colour, palette); made.push_back ({ t, &spec }); }
        for (auto& b : tp.buses)
            if (auto* bt = routing::createBus (e, b.name))
            {
                detail::colour (*bt, b.colour, palette);
                for (auto& in : b.inserts) detail::insert (e, bt->pluginList, in, detail::beforeFader (*bt));
                busByName[b.name] = bt;
                if (b.output != nullptr) busOutputs.push_back ({ bt, b.output });
            }
        juce::StringArray outs;                               // the interface's outputs, in order
        auto& dm = e.engine.getDeviceManager();
        for (int i = 0; i < dm.getNumWaveOutDevices(); ++i)
            if (auto* d = dm.getWaveOutDevice (i); d != nullptr && d->isEnabled()) outs.add (d->getDeviceID());
        for (auto& [bt, to] : busOutputs)
        {
            const juce::String dest (to);
            if (dest.startsWith ("@out:"))
            {
                // straight to an output of the interface, past the master; without that output it is muted, so it never doubles the mix
                const int n = dest.fromFirstOccurrenceOf (":", false, false).getIntValue();
                if (n < outs.size()) bt->getOutput().setOutputToDeviceID (outs[n]);
                else bt->setMute (true);
            }
            else if (auto it = busByName.find (to); it != busByName.end()) bt->getOutput().setOutputToTrack (it->second);
        }

        // routing, sends, processors, inputs
        juce::Array<te::InputDeviceInstance*> waveIns;
        for (auto* in : e.getAllInputDevices())
            if (in->getInputDevice().getDeviceType() == te::InputDevice::waveDevice) waveIns.add (in);
        for (auto& [t, spec] : made)
        {
            if (spec->output != nullptr) if (auto it = busByName.find (spec->output); it != busByName.end()) t->getOutput().setOutputToTrack (it->second);
            for (auto& s : spec->sends)
                if (auto it = busByName.find (s.bus); it != busByName.end()) routing::addSend (*t, routing::busNumberOf (*it->second), false, s.db);
            for (auto& in : spec->inserts) detail::insert (e, t->pluginList, in, detail::beforeFader (*t));
            if (spec->input > 0 && spec->input <= waveIns.size())
                [[maybe_unused]] auto r = waveIns[spec->input - 1]->setTarget (t->itemID, true, nullptr, 0);
        }

        for (auto& in : tp.master) detail::insert (e, e.getMasterPluginList(), in, -1);

        for (auto& m : tp.markers)
            if (auto c = dynamic_cast<te::MarkerClip*> (e.getMarkerManager().createMarker (-1, te::TimePosition::fromSeconds (m.seconds), te::TimeDuration::fromSeconds (0.5), nullptr).get()))
                c->setName (m.name);

        // the engine keeps its own tracks (master, tempo, markers...) first, and would put them there a moment later
        // through the undo history, leaving a stray first Undo in the new session: done here, outside it
        te::TrackList::sortTracksByType (e.state, nullptr);
    }
}
