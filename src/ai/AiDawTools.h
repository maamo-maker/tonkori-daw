#pragma once

#include "AiCore.h"
#include "../engine/Power.h"
#include "../fx/FxCore.h"

/*  What Claude may do in a session: a short list, each one thing, each undoable.
    Tools that read: session_overview, plugin_parameters.
    Tools that change (Act only): set_track, add_insert, set_plugin_parameter, bypass_insert, add_marker.
    Tools that remove (Act only, always asked): remove_insert.

    Tracks are numbered from 1 as in the mixer; 0 is the master. Inserts are numbered from 1
    as on the strip. Everything here runs on the message thread. */

namespace tonkori::ai
{
    namespace daw
    {
        inline te::AudioTrack* trackAt (te::Edit& e, int number)
        {
            auto tracks = te::getAudioTracks (e);
            return juce::isPositiveAndBelow (number - 1, tracks.size()) ? tracks[number - 1] : nullptr;
        }
        inline te::PluginList* chain (te::Edit& e, int track)
        {
            if (track == 0) return &e.getMasterPluginList();
            if (auto* t = trackAt (e, track)) return &t->pluginList;
            return nullptr;
        }
        inline juce::Array<te::Plugin*> inserts (te::PluginList& list)
        {
            juce::Array<te::Plugin*> out;
            for (auto* p : list.getPlugins()) if (tonkori::power::isUserPlugin (p)) out.add (p);
            return out;
        }
        inline te::Plugin* insertAt (te::Edit& e, int track, int slot, juce::String& error)
        {
            auto* list = chain (e, track);
            if (list == nullptr) { error = "There is no track " + juce::String (track) + "."; return nullptr; }
            auto all = inserts (*list);
            if (! juce::isPositiveAndBelow (slot - 1, all.size())) { error = "That channel has " + juce::String (all.size()) + " inserts; there is no insert " + juce::String (slot) + "."; return nullptr; }
            return all[slot - 1];
        }
        inline juce::String channelName (te::Edit& e, int track)
        {
            if (track == 0) return "the master";
            if (auto* t = trackAt (e, track)) return t->getName();
            return "track " + juce::String (track);
        }
        inline juce::var insertList (te::PluginList& list)
        {
            juce::Array<juce::var> out;
            int slot = 0;
            for (auto* p : inserts (list)) out.add (object ({ { "slot", ++slot }, { "name", p->getName() }, { "bypassed", ! p->isEnabled() } }));
            return juce::var (out);
        }
        inline double round2 (double v) { return std::round (v * 100.0) / 100.0; }

        /** A parameter set through the undo history: the engine's own fader, pan and plug-in parameters
            are not undoable when set directly, and what the Assistant changes must be. */
        struct ParamChange : juce::UndoableAction
        {
            ParamChange (te::AutomatableParameter::Ptr prm, float to) : p (std::move (prm)), before (p->getCurrentValue()), after (to) {}
            bool perform() override { p->setParameter (after, juce::sendNotification); return true; }
            bool undo() override    { p->setParameter (before, juce::sendNotification); return true; }
            te::AutomatableParameter::Ptr p;
            float before, after;
        };
        inline void setParam (te::Edit& e, te::AutomatableParameter::Ptr p, float value)
        {
            const auto range = p->getValueRange();
            e.getUndoManager().perform (new ParamChange (p, juce::jlimit (range.getStart(), range.getEnd(), value)));
        }
    }

    /** The session's tools. `edit` may return null (no session open): every tool says so. */
    inline std::vector<Tool> dawTools (std::function<te::Edit*()> edit)
    {
        using Kind = Tool::Kind;
        std::vector<Tool> tools;
        auto add = [&] (const char* name, const char* description, Kind kind, std::vector<Field> fields,
                        std::function<juce::var (te::Edit&, const juce::var&, juce::String&)> run,
                        std::function<juce::String (te::Edit&, const juce::var&)> describe = {})
        {
            Tool t;
            t.name = name; t.description = description; t.kind = kind; t.inputSchema = schema (fields);
            t.run = [edit, run, describe, kind] (const juce::var& in, juce::String& error) -> juce::var
            {
                auto* e = edit();
                if (e == nullptr) { error = "No session is open."; return {}; }
                if (kind != Kind::reads) e->getUndoManager().beginNewTransaction ("Assistant: " + (describe ? describe (*e, in) : juce::String ("change")));
                return run (*e, in, error);
            };
            t.describe = [edit, describe, name] (const juce::var& in) { auto* e = edit(); return e != nullptr && describe ? describe (*e, in) : juce::String (name); };
            tools.push_back (std::move (t));
        };

        add ("session_overview", "The open session: sample rate, tempo, length, loop, every track (number, name, fader in dB, pan, mute, solo, frozen, clips, inserts), the master's inserts and the markers. Call this first.",
             Kind::reads, {},
             [] (te::Edit& e, const juce::var&, juce::String&) -> juce::var
             {
                 juce::Array<juce::var> tracks, markers;
                 int n = 0;
                 for (auto* t : te::getAudioTracks (e))
                 {
                     auto* vol = t->getVolumePlugin();
                     tracks.add (object ({ { "number", ++n }, { "name", t->getName() },
                                           { "fader_db", vol != nullptr ? daw::round2 (vol->getVolumeDb()) : 0.0 }, { "pan", vol != nullptr ? daw::round2 (vol->getPan()) : 0.0 },
                                           { "muted", t->isMuted (false) }, { "soloed", t->isSolo (false) }, { "frozen", tonkori::power::isFrozen (*t) },
                                           { "clips", t->getClips().size() }, { "inserts", daw::insertList (t->pluginList) } }));
                 }
                 for (auto* m : e.getMarkerManager().getMarkers())
                     markers.add (object ({ { "name", m->getName() }, { "time_seconds", daw::round2 (m->getPosition().getStart().inSeconds()) } }));
                 auto& tr = e.getTransport();
                 const auto loop = tr.getLoopRange();
                 return object ({ { "sample_rate", e.engine.getDeviceManager().getSampleRate() }, { "tempo_bpm", daw::round2 (e.tempoSequence.getTempo (0)->getBpm()) },
                                  { "length_seconds", daw::round2 (e.getLength().inSeconds()) }, { "playing", tr.isPlaying() },
                                  { "loop", object ({ { "on", tr.looping.get() }, { "start_seconds", daw::round2 (loop.getStart().inSeconds()) }, { "end_seconds", daw::round2 (loop.getEnd().inSeconds()) } }) },
                                  { "tracks", juce::var (tracks) }, { "master_inserts", daw::insertList (e.getMasterPluginList()) }, { "markers", juce::var (markers) } });
             });

        add ("plugin_parameters", "The parameters of one insert: name and current value as the plug-in shows it. Track 0 is the master.",
             Kind::reads, { { "track", "integer", "Track number from 1, or 0 for the master", true }, { "slot", "integer", "Insert number on that channel, from 1", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* p = daw::insertAt (e, (int) in["track"], (int) in["slot"], error);
                 if (p == nullptr) return {};
                 juce::Array<juce::var> params;
                 for (auto* a : p->getAutomatableParameters())
                 {
                     if (params.size() >= 80) break;
                     params.add (object ({ { "name", a->getParameterName() }, { "value", a->getCurrentValueAsString() } }));
                 }
                 return object ({ { "plugin", p->getName() }, { "bypassed", ! p->isEnabled() }, { "parameters", juce::var (params) } });
             });

        add ("set_track", "Change a track: its name, fader (dB), pan (-1 left to 1 right), mute or solo. Give only what should change.",
             Kind::changes, { { "track", "integer", "Track number from 1", true }, { "name", "string", "New name" }, { "fader_db", "number", "Fader in dB, -60 to 6" },
                              { "pan", "number", "-1 (left) to 1 (right)" }, { "mute", "boolean", "Muted or not" }, { "solo", "boolean", "Soloed or not" } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* t = daw::trackAt (e, (int) in["track"]);
                 if (t == nullptr) { error = "There is no track " + in["track"].toString() + "."; return {}; }
                 if (in.hasProperty ("name") && in["name"].toString().trim().isNotEmpty()) t->setName (in["name"].toString().trim());
                 auto& um = e.getUndoManager();
                 if (auto* vol = t->getVolumePlugin())
                 {
                     if (in.hasProperty ("fader_db")) daw::setParam (e, vol->volParam, te::decibelsToVolumeFaderPosition ((float) juce::jlimit (-60.0, 6.0, (double) in["fader_db"])));
                     if (in.hasProperty ("pan")) daw::setParam (e, vol->panParam, (float) juce::jlimit (-1.0, 1.0, (double) in["pan"]));
                 }
                 if (in.hasProperty ("mute")) t->state.setProperty (te::IDs::mute, (bool) in["mute"], &um);
                 if (in.hasProperty ("solo")) t->state.setProperty (te::IDs::solo, (bool) in["solo"], &um);
                 auto* vol = t->getVolumePlugin();
                 return object ({ { "name", t->getName() }, { "fader_db", vol != nullptr ? daw::round2 (vol->getVolumeDb()) : 0.0 }, { "pan", vol != nullptr ? daw::round2 (vol->getPan()) : 0.0 },
                                  { "muted", t->isMuted (false) }, { "soloed", t->isSolo (false) } });
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 juce::StringArray parts;
                 if (in.hasProperty ("name")) parts.add ("rename to \"" + in["name"].toString() + "\"");
                 if (in.hasProperty ("fader_db")) parts.add ("fader to " + juce::String ((double) in["fader_db"], 1) + " dB");
                 if (in.hasProperty ("pan")) parts.add ("pan to " + juce::String ((double) in["pan"], 2));
                 if (in.hasProperty ("mute")) parts.add ((bool) in["mute"] ? "mute" : "unmute");
                 if (in.hasProperty ("solo")) parts.add ((bool) in["solo"] ? "solo" : "unsolo");
                 return daw::channelName (e, (int) in["track"]) + ": " + (parts.isEmpty() ? juce::String ("no change") : parts.joinIntoString (", "));
             });

        add ("add_insert", "Insert one of Tonkori's own processors at the end of a channel's inserts (before the fader). Name it as in the Plug-ins menu, for example Compressor, Limiter, Parametric EQ, Multiband Dynamics.",
             Kind::changes, { { "track", "integer", "Track number from 1, or 0 for the master", true }, { "processor", "string", "The processor's name", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* list = daw::chain (e, (int) in["track"]);
                 if (list == nullptr) { error = "There is no track " + in["track"].toString() + "."; return {}; }
                 if (! list->canInsertPlugin()) { error = "That chain is full."; return {}; }
                 const auto wanted = in["processor"].toString().trim();
                 juce::String id; juce::StringArray names;
                 for (auto& fx : tonkori::fx::catalogue())
                 {
                     names.add (fx.info.name);
                     if (fx.info.name.equalsIgnoreCase (wanted) || fx.info.id.equalsIgnoreCase (wanted)) id = fx.info.id;
                 }
                 if (id.isEmpty()) { error = "There is no processor called " + wanted + ". The processors are: " + names.joinIntoString (", ") + "."; return {}; }
                 auto proc = tonkori::fx::create (id);
                 juce::PluginDescription d;
                 proc->fillInPluginDescription (d);
                 auto p = e.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                 if (p == nullptr) { error = "The processor could not be made."; return {}; }
                 int at = -1;                                                  // before the fader: after the inserts already there
                 const auto all = list->getPlugins();
                 for (int i = 0; i < all.size(); ++i) if (dynamic_cast<te::VolumeAndPanPlugin*> (all[i].get()) != nullptr) { at = i; break; }
                 list->insertPlugin (p, at, nullptr);
                 return object ({ { "inserted", p->getName() }, { "slot", daw::inserts (*list).indexOf (p.get()) + 1 } });
             },
             [] (te::Edit& e, const juce::var& in) { return daw::channelName (e, (int) in["track"]) + ": insert " + in["processor"].toString(); });

        add ("set_plugin_parameter", "Set one parameter of an insert. Give the value as the plug-in writes it, for example -18 for a threshold in dB, 3 for a ratio, 250 for milliseconds. Read plugin_parameters first for the names.",
             Kind::changes, { { "track", "integer", "Track number from 1, or 0 for the master", true }, { "slot", "integer", "Insert number from 1", true },
                              { "parameter", "string", "The parameter's name as plugin_parameters gives it", true }, { "value", "string", "The new value, as text", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* p = daw::insertAt (e, (int) in["track"], (int) in["slot"], error);
                 if (p == nullptr) return {};
                 const auto wanted = in["parameter"].toString().trim();
                 te::AutomatableParameter* found = nullptr;
                 for (auto* a : p->getAutomatableParameters()) if (a->getParameterName().equalsIgnoreCase (wanted)) { found = a; break; }
                 if (found == nullptr) for (auto* a : p->getAutomatableParameters()) if (a->getParameterName().containsIgnoreCase (wanted)) { found = a; break; }
                 if (found == nullptr) { error = p->getName() + " has no parameter called " + wanted + "."; return {}; }
                 daw::setParam (e, found, found->stringToValue (in["value"].toString()));
                 return object ({ { "parameter", found->getParameterName() }, { "now", found->getCurrentValueAsString() } });
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 juce::String error;
                 auto* p = daw::insertAt (e, (int) in["track"], (int) in["slot"], error);
                 return daw::channelName (e, (int) in["track"]) + ", " + (p != nullptr ? p->getName() : "insert " + in["slot"].toString()) + ": " + in["parameter"].toString() + " to " + in["value"].toString();
             });

        add ("bypass_insert", "Bypass an insert, or bring it back.",
             Kind::changes, { { "track", "integer", "Track number from 1, or 0 for the master", true }, { "slot", "integer", "Insert number from 1", true }, { "bypassed", "boolean", "True to bypass", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* p = daw::insertAt (e, (int) in["track"], (int) in["slot"], error);
                 if (p == nullptr) return {};
                 p->state.setProperty (te::IDs::enabled, ! (bool) in["bypassed"], &e.getUndoManager());
                 return object ({ { "plugin", p->getName() }, { "bypassed", ! p->isEnabled() } });
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 juce::String error;
                 auto* p = daw::insertAt (e, (int) in["track"], (int) in["slot"], error);
                 return daw::channelName (e, (int) in["track"]) + ": " + ((bool) in["bypassed"] ? "bypass " : "switch on ") + (p != nullptr ? p->getName() : "insert " + in["slot"].toString());
             });

        add ("add_marker", "Put a named marker on the timeline.",
             Kind::changes, { { "time_seconds", "number", "Where, in seconds from the start", true }, { "name", "string", "The marker's name", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 const auto at = te::TimePosition::fromSeconds (juce::jmax (0.0, (double) in["time_seconds"]));
                 auto m = dynamic_cast<te::MarkerClip*> (e.getMarkerManager().createMarker (-1, at, te::TimeDuration::fromSeconds (0.5), nullptr).get());
                 if (m == nullptr) { error = "The marker could not be made."; return {}; }
                 m->setName (in["name"].toString().trim());
                 return object ({ { "marker", m->getName() }, { "time_seconds", daw::round2 (at.inSeconds()) } });
             },
             [] (te::Edit&, const juce::var& in) { return "Marker \"" + in["name"].toString() + "\" at " + juce::String ((double) in["time_seconds"], 2) + " s"; });

        add ("remove_insert", "Remove an insert from a channel. The person at the desk is always asked first.",
             Kind::removes, { { "track", "integer", "Track number from 1, or 0 for the master", true }, { "slot", "integer", "Insert number from 1", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* p = daw::insertAt (e, (int) in["track"], (int) in["slot"], error);
                 if (p == nullptr) return {};
                 const auto name = p->getName();
                 p->deleteFromParent();
                 return object ({ { "removed", name } });
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 juce::String error;
                 auto* p = daw::insertAt (e, (int) in["track"], (int) in["slot"], error);
                 return daw::channelName (e, (int) in["track"]) + ": remove " + (p != nullptr ? p->getName() : "insert " + in["slot"].toString());
             });

        return tools;
    }
}
