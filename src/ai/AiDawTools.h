#pragma once

#include "AiCore.h"
#include "../engine/Power.h"
#include "../fx/FxCore.h"
#include "../model/Bypass.h"
#include "../model/ClipFades.h"
#include "../model/Routing.h"
#include "../model/Automation.h"
#include "../engine/MixAnalysis.h"
#include "../util/NumberText.h"

/*  What Claude may do in a session: each tool one thing; each change to the session one undo step.
    Tools that read: session_overview, plugin_parameters, track_clips, midi_notes; and (Phase 2, "reach") track_detail,
        routing, automation, find_presets, measure_track.
    Tools that change (Act only): set_track, add_track, add_insert, set_plugin_parameter, bypass_insert, add_marker,
        set_clip, split_clip, set_send, add_midi_note, transpose_midi_clip, and two that move the transport and not the
        session (set_loop, transport: nothing for Undo to undo); and (Phase 2) apply_preset, draw_automation, set_fade,
        set_output, set_tempo, move_marker, and freeze_track (a render: frozen false undoes it, not Undo).
    Tools that remove (Act only, always asked): remove_insert, remove_clip, remove_midi_notes, clear_automation.

    Clips are numbered from 1 along their track, in the order they start.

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
            for (auto* p : inserts (list)) out.add (object ({ { "slot", ++slot }, { "name", p->getName() }, { "bypassed", tonkori::bypass::isBypassed (*p) } }));
            return juce::var (out);
        }
        inline double round2 (double v) { return std::round (v * 100.0) / 100.0; }
        inline double round3 (double v) { return std::round (v * 1000.0) / 1000.0; }
        /** As the MIDI editor names pitches: 60 is C4. */
        inline juce::String pitchName (int n)
        {
            static const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            return juce::String (names[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
        }

        /** A track's clips in the order they start (the numbering the tools use). */
        inline juce::Array<te::Clip*> clipsInOrder (te::AudioTrack& t)
        {
            juce::Array<te::Clip*> out;
            for (auto* c : t.getClips()) out.add (c);
            std::stable_sort (out.begin(), out.end(), [] (te::Clip* a, te::Clip* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
            return out;
        }
        inline te::Clip* clipAt (te::Edit& e, int track, int clip, juce::String& error)
        {
            auto* t = trackAt (e, track);
            if (t == nullptr) { error = "There is no track " + juce::String (track) + "."; return nullptr; }
            auto all = clipsInOrder (*t);
            if (! juce::isPositiveAndBelow (clip - 1, all.size())) { error = t->getName() + " has " + juce::String (all.size()) + " clips; there is no clip " + juce::String (clip) + "."; return nullptr; }
            return all[clip - 1];
        }
        inline juce::String clipName (te::Edit& e, int track, int clip)
        {
            juce::String error;
            if (auto* c = clipAt (e, track, clip, error)) return "\"" + c->getName() + "\" on " + channelName (e, track);
            return "clip " + juce::String (clip) + " on " + channelName (e, track);
        }
        /** A bus by its name, or by its number among the buses (from 1); or any other track by its name. */
        inline te::AudioTrack* busNamed (te::Edit& e, const juce::var& which)
        {
            auto all = tonkori::routing::buses (e);
            const auto text = which.toString().trim();
            for (auto* b : all) if (b->getName().equalsIgnoreCase (text)) return b;
            const int n = text.getIntValue();
            if (text.containsOnly ("0123456789") && juce::isPositiveAndBelow (n - 1, all.size())) return all[n - 1];
            for (auto* t : te::getAudioTracks (e)) if (text.isNotEmpty() && t->getName().equalsIgnoreCase (text) && tonkori::routing::canTakeOutputs (*t)) return t;
            return nullptr;
        }
        inline juce::var sendList (te::AudioTrack& t)
        {
            juce::Array<juce::var> out;
            for (auto* b : tonkori::routing::receivers (t.edit))
                if (auto* s = tonkori::routing::findSend (t, tonkori::routing::busNumberOf (*b)))
                    out.add (object ({ { "bus", b->getName() }, { "level_db", round2 (s->getGainDb()) }, { "on", s->isEnabled() } }));
            return juce::var (out);
        }

        /** A parameter set through the undo history: the engine's own fader, pan and plug-in parameters
            are not undoable when set directly, and what the Assistant changes must be. */
        struct ParamChange : juce::UndoableAction
        {
            /*  The parameter is found again each time, by its plug-in's id and its own. Held by pointer it would be kept
                alive by the undo history, which a session destroys after its plug-ins: a parameter with an automation
                curve then reached for the plug-in it had outlived, and closing the session crashed. */
            ParamChange (te::AutomatableParameter& prm, float to)
                : edit (prm.getEdit()), owner (prm.getPlugin() != nullptr ? prm.getPlugin()->itemID : te::EditItemID()), id (prm.paramID),
                  before (prm.getCurrentValue()), after (to) {}
            bool perform() override { set (after); return true; }
            bool undo() override    { set (before); return true; }

            te::AutomatableParameter::Ptr find() const
            {
                if (auto plugin = edit.getPluginCache().getPluginFor (owner)) return plugin->getAutomatableParameterByID (id);
                return {};
            }
            void set (float v) { if (auto p = find()) p->setParameter (v, juce::sendNotification); }

            te::Edit& edit;                       // the history this action lives in is the edit's own
            te::EditItemID owner;
            juce::String id;
            float before, after;
        };
        inline void setParam (te::Edit& e, te::AutomatableParameter::Ptr p, float value)
        {
            const auto range = p->getValueRange();
            e.getUndoManager().perform (new ParamChange (*p, juce::jlimit (range.getStart(), range.getEnd(), value)));
        }

        /** True while an approved plan's changes run: they share the one Undo step beginPlan began. */
        inline std::atomic<bool>& planFlag() { static std::atomic<bool> open { false }; return open; }
        inline bool planOpen() { return planFlag().load(); }
        /** Held while a plan runs: the engine begins a new step by itself a third of a second after a change, and a plan with something
            slow in it came apart (one Undo took back its last changes only). */
        inline std::unique_ptr<te::Edit::UndoTransactionInhibitor>& planStep() { static std::unique_ptr<te::Edit::UndoTransactionInhibitor> held; return held; }
        /** One Undo step for all the changes of a plan the person approved as one ("Assistant: 3 changes"). Both on the message thread. */
        inline void beginPlan (te::Edit& e, const juce::StringArray& plan)
        {
            e.getUndoManager().beginNewTransaction ("Assistant: " + (plan.size() == 1 ? plan[0] : juce::String (plan.size()) + " changes"));
            planStep() = std::make_unique<te::Edit::UndoTransactionInhibitor> (e);
            planFlag() = true;
        }
        inline void endPlan() { planFlag() = false; planStep().reset(); }

        /** Ask Claude about this: what is meant, by the numbers the tools use. */
        inline juce::String aboutTrack (te::Edit& e, te::Track& t)
        {
            if (t.isMasterTrack() || dynamic_cast<te::MasterTrack*> (&t) != nullptr) return "the master";
            const int n = te::getAudioTracks (e).indexOf (dynamic_cast<te::AudioTrack*> (&t)) + 1;
            if (n <= 0) return "\"" + t.getName() + "\"";
            return "track " + juce::String (n) + ", \"" + t.getName() + "\"";
        }
        inline juce::String aboutClip (te::Edit& e, te::Clip& c)
        {
            auto* t = dynamic_cast<te::AudioTrack*> (c.getTrack());
            const int track = t != nullptr ? te::getAudioTracks (e).indexOf (t) + 1 : 0;
            const int number = t != nullptr ? clipsInOrder (*t).indexOf (&c) + 1 : 0;
            const auto where = juce::String (c.getPosition().getStart().inSeconds(), 2) + " to " + juce::String (c.getPosition().getEnd().inSeconds(), 2) + " s";
            if (track <= 0 || number <= 0) return "the clip \"" + c.getName() + "\", " + where;
            return "clip " + juce::String (number) + " on track " + juce::String (track) + ", \"" + c.getName() + "\", " + where;
        }
        inline juce::String aboutPlugin (te::Edit& e, te::Plugin& p)
        {
            auto* list = p.getOwnerList();
            const int slot = list != nullptr ? inserts (*list).indexOf (&p) + 1 : 0;
            if (list == &e.getMasterPluginList()) return p.getName() + ", insert " + juce::String (slot) + " on the master";
            if (auto* t = dynamic_cast<te::AudioTrack*> (p.getOwnerTrack()))
                return p.getName() + ", insert " + juce::String (slot) + " on track " + juce::String (te::getAudioTracks (e).indexOf (t) + 1) + " (\"" + t->getName() + "\")";
            return p.getName();
        }
        inline juce::String aboutRange (te::TimeRange r)
        {
            return "the selection from " + juce::String (r.getStart().inSeconds(), 2) + " to " + juce::String (r.getEnd().inSeconds(), 2) + " s";
        }

        /** Tonkori's own processor inside an insert, if it is one. */
        inline tonkori::fx::Processor* ownProcessor (te::Plugin* p)
        {
            if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p)) return dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance());
            return nullptr;
        }

        /** An insert as track_detail shows it: slot, name, bypassed, and the preset last loaded on Tonkori's own. */
        inline juce::var insertDetail (te::PluginList& list)
        {
            juce::Array<juce::var> out;
            int slot = 0;
            for (auto* p : inserts (list))
            {
                auto o = object ({ { "slot", ++slot }, { "name", p->getName() }, { "bypassed", ! p->isEnabled() } });
                if (auto* proc = ownProcessor (p); proc != nullptr && proc->currentPresetName().isNotEmpty())
                {
                    o.getDynamicObject()->setProperty ("preset", proc->currentPresetName());
                    o.getDynamicObject()->setProperty ("preset_modified", proc->currentPresetModified());
                }
                out.add (o);
            }
            return juce::var (out);
        }

        /** Which slot a parameter's insert is in (from 1); 0 for the track's own fader and pan. */
        inline int slotOf (te::AudioTrack& t, te::AutomatableParameter& p)
        {
            return inserts (t.pluginList).indexOf (p.getPlugin()) + 1;
        }

        /** A parameter to automate: on slot 0 (or none) the track's fader ("volume") or pan; on an insert, by its name. */
        inline te::AutomatableParameter* parameterNamed (te::Edit& e, int track, int slot, const juce::String& name, juce::String& error)
        {
            auto* t = trackAt (e, track);
            if (t == nullptr) { error = "There is no track " + juce::String (track) + "."; return nullptr; }
            const auto wanted = name.trim();
            if (slot <= 0)
            {
                if (wanted.equalsIgnoreCase ("volume") || wanted.equalsIgnoreCase ("fader") || wanted.equalsIgnoreCase ("level")) return tonkori::automation::volumeOf (*t);
                if (wanted.equalsIgnoreCase ("pan")) return tonkori::automation::panOf (*t);
                error = "Without a slot the parameter is the track's own: volume or pan. For an insert's parameter, give its slot; there is no parameter called " + wanted + " on the fader.";
                return nullptr;
            }
            auto* p = insertAt (e, track, slot, error);
            if (p == nullptr) return nullptr;
            for (auto* a : p->getAutomatableParameters()) if (tonkori::automation::isOwn (*a) && a->getParameterName().equalsIgnoreCase (wanted)) return a;
            for (auto* a : p->getAutomatableParameters()) if (tonkori::automation::isOwn (*a) && a->getParameterName().containsIgnoreCase (wanted)) return a;
            error = p->getName() + " has no parameter called " + wanted + ".";
            return nullptr;
        }
        inline juce::String parameterLabel (te::Edit& e, int track, te::AutomatableParameter& p)
        {
            return channelName (e, track) + ", " + tonkori::automation::displayName (p);
        }

        /** The parameters of a track that have a curve. */
        inline juce::var automatedList (te::AudioTrack& t)
        {
            juce::Array<juce::var> out;
            for (auto* p : tonkori::automation::ownParams (t))
                if (p->getCurve().getNumPoints() > 0)
                    out.add (object ({ { "parameter", tonkori::automation::displayName (*p) }, { "slot", slotOf (t, *p) }, { "points", p->getCurve().getNumPoints() } }));
            return juce::var (out);
        }

        /** "96" or "96.5". */
        inline juce::String bpmText (double v) { return std::abs (v - std::round (v)) < 0.005 ? juce::String (juce::roundToInt (v)) : juce::String (v, 2); }

        /** Fade shapes as Claude names them, and as FadeSpec does. */
        inline const std::vector<std::pair<const char*, const char*>>& fadeShapes()
        {
            static const std::vector<std::pair<const char*, const char*>> s { { "linear", "linear" }, { "equal_power", "equalPower" }, { "s_curve", "sCurve" },
                                                                              { "exponential", "exponential" }, { "db_linear", "dBLinear" } };
            return s;
        }

        /** The session's markers, in time order (the numbering move_marker uses). */
        inline juce::Array<te::MarkerClip*> markersInOrder (te::Edit& e)
        {
            juce::Array<te::MarkerClip*> out;
            for (auto* m : e.getMarkerManager().getMarkers()) out.add (m);
            std::stable_sort (out.begin(), out.end(), [] (te::MarkerClip* a, te::MarkerClip* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
            return out;
        }
        inline te::MarkerClip* markerNamed (te::Edit& e, const juce::var& which, juce::String& error)
        {
            const auto all = markersInOrder (e);
            const auto text = which.toString().trim();
            for (auto* m : all) if (m->getName().equalsIgnoreCase (text)) return m;
            const int n = text.getIntValue();
            if (text.containsOnly ("0123456789") && juce::isPositiveAndBelow (n - 1, all.size())) return all[n - 1];
            juce::StringArray names;
            for (auto* m : all) names.add (m->getName());
            error = all.isEmpty() ? juce::String ("This session has no markers.") : "There is no marker called " + text + ". The markers are: " + names.joinIntoString (", ") + ".";
            return nullptr;
        }

        /** The loop if it is on, otherwise the whole session; and how to say which. */
        inline te::TimeRange measuredRange (te::Edit& e, juce::String& what)
        {
            auto& tr = e.getTransport();
            what = "the whole session";
            if (tr.looping.get() && tr.getLoopRange().getLength().inSeconds() > 0.5) { what = "the loop"; return tr.getLoopRange(); }
            return { te::TimePosition(), te::TimePosition() + e.getLength() };
        }
    }

    /** Renders some tracks over a range to a file, without the master's inserts; empty if it could not. The app passes its
        own (progress and Cancel); the default renders directly, as the self-test needs. */
    using RenderTracks = std::function<juce::File (te::Edit&, te::TimeRange, juce::Array<te::Track*>, const juce::File&)>;
    /** Measures a rendered file; false if it was stopped. */
    using AnalyseFile = std::function<bool (te::Edit&, const juce::File&, tonkori::mix::Figures&)>;

    inline juce::File renderDirect (te::Edit& e, te::TimeRange range, juce::Array<te::Track*> tracks, const juce::File& dest)
    {
        te::Renderer::Parameters p (e);
        for (auto* t : tracks) p.tracksByThemselves.add (t->itemID);       // measured though muted (engine patch 0041)
        const tonkori::power::WithFeeders through (tracks);
        p.tracksToDo = te::toBitSet (tracks);
        p.destFile = dest;
        p.audioFormat = e.engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = e.engine.getDeviceManager().getSampleRate() > 0 ? e.engine.getDeviceManager().getSampleRate() : 48000.0;
        p.blockSizeForAudio = 512;
        p.time = range;
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        dest.deleteFile();
        return te::Renderer::renderToFile ("Measuring", p);
    }
    inline bool analyseDirect (te::Edit& e, const juce::File& f, tonkori::mix::Figures& out)
    {
        out = tonkori::mix::analyse (f, e.engine.getAudioFileFormatManager().readFormatManager);
        return out.complete;
    }

    /** The session's tools. `edit` may return null (no session open): every tool says so. measure_track renders with
        `render` and measures with `analyse` (both direct if left out). */
    inline std::vector<Tool> dawTools (std::function<te::Edit*()> edit, RenderTracks render = {}, AnalyseFile analyse = {})
    {
        if (! render) render = renderDirect;
        if (! analyse) analyse = analyseDirect;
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
                if (kind != Kind::reads && ! daw::planOpen()) e->getUndoManager().beginNewTransaction ("Assistant: " + (describe ? describe (*e, in) : juce::String ("change")));
                return run (*e, in, error);
            };
            t.describe = [edit, describe, name] (const juce::var& in) { auto* e = edit(); return e != nullptr && describe ? describe (*e, in) : juce::String (name); };
            tools.push_back (std::move (t));
        };

        add ("session_overview", "The open session: sample rate, tempo, length, loop, every track (number, name, fader in dB, pan, mute, solo, frozen, clips, inserts), the master's inserts and the markers. "
                                 "Above 32 tracks each track is listed by name and level only; track_detail gives one track whole. Call this first.",
             Kind::reads, {},
             [] (te::Edit& e, const juce::var&, juce::String&) -> juce::var
             {
                 juce::Array<juce::var> tracks, markers;
                 int n = 0;
                 const auto all = te::getAudioTracks (e);
                 const bool brief = all.size() > 32;                       // a big session's whole view passed 20,000 characters
                 for (auto* t : all)
                 {
                     auto* vol = t->getVolumePlugin();
                     if (brief)
                     {
                         tracks.add (object ({ { "number", ++n }, { "name", t->getName() }, { "fader_db", vol != nullptr ? daw::round2 (vol->getVolumeDb()) : 0.0 },
                                               { "muted", t->isMuted (false) }, { "soloed", t->isSolo (false) }, { "is_bus", tonkori::routing::isBus (*t) } }));
                         continue;
                     }
                     tracks.add (object ({ { "number", ++n }, { "name", t->getName() },
                                           { "fader_db", vol != nullptr ? daw::round2 (vol->getVolumeDb()) : 0.0 }, { "pan", vol != nullptr ? daw::round2 (vol->getPan()) : 0.0 },
                                           { "muted", t->isMuted (false) }, { "soloed", t->isSolo (false) }, { "frozen", tonkori::power::isFrozen (*t) },
                                           { "clips", t->getClips().size() }, { "inserts", daw::insertList (t->pluginList) },
                                           { "is_bus", tonkori::routing::isBus (*t) }, { "sends", daw::sendList (*t) } }));
                 }
                 for (auto* m : e.getMarkerManager().getMarkers())
                     markers.add (object ({ { "name", m->getName() }, { "time_seconds", daw::round2 (m->getPosition().getStart().inSeconds()) } }));
                 auto& tr = e.getTransport();
                 const auto loop = tr.getLoopRange();
                 auto o = object ({ { "sample_rate", e.engine.getDeviceManager().getSampleRate() }, { "tempo_bpm", daw::round2 (e.tempoSequence.getTempo (0)->getBpm()) },
                                    { "length_seconds", daw::round2 (e.getLength().inSeconds()) }, { "playing", tr.isPlaying() },
                                    { "loop", object ({ { "on", tr.looping.get() }, { "start_seconds", daw::round2 (loop.getStart().inSeconds()) }, { "end_seconds", daw::round2 (loop.getEnd().inSeconds()) } }) },
                                    { "tracks", juce::var (tracks) }, { "master_inserts", daw::insertList (e.getMasterPluginList()) }, { "markers", juce::var (markers) } });
                 if (brief)
                     o.getDynamicObject()->setProperty ("note", "This session has " + juce::String (all.size()) + " tracks, so each is listed by name and level only. "
                                                        "track_detail gives one track's inserts, sends, clips, output and automation; routing gives every output and send.");
                 return o;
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
                 return object ({ { "plugin", p->getName() }, { "bypassed", tonkori::bypass::isBypassed (*p) }, { "parameters", juce::var (params) } });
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
                 return object ({ { "plugin", p->getName() }, { "bypassed", tonkori::bypass::isBypassed (*p) } });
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

        //==============================================================================
        // clips
        add ("track_clips", "The clips on one track, in the order they start: number, name, kind (audio or midi), start and length in seconds, and for audio its gain in dB, fades in milliseconds and whether it is muted.",
             Kind::reads, { { "track", "integer", "Track number from 1", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* t = daw::trackAt (e, (int) in["track"]);
                 if (t == nullptr) { error = "There is no track " + in["track"].toString() + "."; return {}; }
                 juce::Array<juce::var> clips;
                 int n = 0;
                 for (auto* c : daw::clipsInOrder (*t))
                 {
                     auto o = object ({ { "number", ++n }, { "name", c->getName() }, { "kind", dynamic_cast<te::MidiClip*> (c) != nullptr ? "midi" : "audio" },
                                        { "start_seconds", daw::round3 (c->getPosition().getStart().inSeconds()) }, { "length_seconds", daw::round3 (c->getPosition().getLength().inSeconds()) } });
                     if (auto* a = dynamic_cast<te::AudioClipBase*> (c))
                     {
                         o.getDynamicObject()->setProperty ("gain_db", daw::round2 (a->getGainDB()));
                         o.getDynamicObject()->setProperty ("fade_in_ms", daw::round2 (a->getFadeIn().inSeconds() * 1000.0));
                         o.getDynamicObject()->setProperty ("fade_out_ms", daw::round2 (a->getFadeOut().inSeconds() * 1000.0));
                         o.getDynamicObject()->setProperty ("muted", a->isMuted());
                     }
                     clips.add (o);
                 }
                 return object ({ { "track", t->getName() }, { "clips", juce::var (clips) } });
             });

        add ("set_clip", "Change one clip: move it (start_seconds), change its length from its start (length_seconds), its name, and for an audio clip its gain in dB, its fades in milliseconds, or mute it. Give only what should change.",
             Kind::changes, { { "track", "integer", "Track number from 1", true }, { "clip", "integer", "Clip number on that track, from 1, as track_clips gives it", true },
                              { "start_seconds", "number", "Where the clip starts" }, { "length_seconds", "number", "How long it is" }, { "name", "string", "New name" },
                              { "gain_db", "number", "Clip gain, -60 to 24 dB (audio)" }, { "fade_in_ms", "number", "Fade in (audio)" }, { "fade_out_ms", "number", "Fade out (audio)" },
                              { "mute", "boolean", "Muted or not (audio)" } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* c = daw::clipAt (e, (int) in["track"], (int) in["clip"], error);
                 if (c == nullptr) return {};
                 auto* a = dynamic_cast<te::AudioClipBase*> (c);
                 if (a == nullptr && (in.hasProperty ("gain_db") || in.hasProperty ("fade_in_ms") || in.hasProperty ("fade_out_ms") || in.hasProperty ("mute")))
                 { error = "That clip is MIDI: it has no gain, fades or mute of this kind."; return {}; }
                 if (in.hasProperty ("name") && in["name"].toString().trim().isNotEmpty()) c->setName (in["name"].toString().trim());
                 if (in.hasProperty ("start_seconds")) c->setStart (te::TimePosition::fromSeconds (juce::jmax (0.0, (double) in["start_seconds"])), false, true);
                 if (in.hasProperty ("length_seconds")) c->setLength (te::TimeDuration::fromSeconds (juce::jmax (0.01, (double) in["length_seconds"])), true);
                 if (a != nullptr)
                 {
                     if (in.hasProperty ("gain_db")) a->setGainDB ((float) juce::jlimit (-60.0, 24.0, (double) in["gain_db"]));
                     if (in.hasProperty ("fade_in_ms")) tonkori::fades::setLength (*a, true, te::TimeDuration::fromSeconds (juce::jmax (0.0, (double) in["fade_in_ms"]) * 0.001));
                     if (in.hasProperty ("fade_out_ms")) tonkori::fades::setLength (*a, false, te::TimeDuration::fromSeconds (juce::jmax (0.0, (double) in["fade_out_ms"]) * 0.001));
                     if (in.hasProperty ("mute")) a->setMuted ((bool) in["mute"]);
                 }
                 auto o = object ({ { "name", c->getName() }, { "start_seconds", daw::round3 (c->getPosition().getStart().inSeconds()) },
                                    { "length_seconds", daw::round3 (c->getPosition().getLength().inSeconds()) } });
                 if (a != nullptr)
                 {
                     o.getDynamicObject()->setProperty ("gain_db", daw::round2 (a->getGainDB()));
                     o.getDynamicObject()->setProperty ("fade_in_ms", daw::round2 (a->getFadeIn().inSeconds() * 1000.0));
                     o.getDynamicObject()->setProperty ("fade_out_ms", daw::round2 (a->getFadeOut().inSeconds() * 1000.0));
                     o.getDynamicObject()->setProperty ("muted", a->isMuted());
                 }
                 return o;
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 juce::StringArray parts;
                 if (in.hasProperty ("name")) parts.add ("rename to \"" + in["name"].toString() + "\"");
                 if (in.hasProperty ("start_seconds")) parts.add ("move to " + juce::String ((double) in["start_seconds"], 3) + " s");
                 if (in.hasProperty ("length_seconds")) parts.add ("length " + juce::String ((double) in["length_seconds"], 3) + " s");
                 if (in.hasProperty ("gain_db")) parts.add ("gain " + juce::String ((double) in["gain_db"], 1) + " dB");
                 if (in.hasProperty ("fade_in_ms")) parts.add ("fade in " + tonkori::numbers::upTo ((double) in["fade_in_ms"], 1) + " ms");
                 if (in.hasProperty ("fade_out_ms")) parts.add ("fade out " + tonkori::numbers::upTo ((double) in["fade_out_ms"], 1) + " ms");
                 if (in.hasProperty ("mute")) parts.add ((bool) in["mute"] ? "mute" : "unmute");
                 return daw::clipName (e, (int) in["track"], (int) in["clip"]) + ": " + (parts.isEmpty() ? juce::String ("no change") : parts.joinIntoString (", "));
             });

        add ("split_clip", "Cut one clip in two at a time inside it. The second piece becomes the next clip number.",
             Kind::changes, { { "track", "integer", "Track number from 1", true }, { "clip", "integer", "Clip number from 1", true }, { "time_seconds", "number", "Where to cut, in seconds from the session's start", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* c = daw::clipAt (e, (int) in["track"], (int) in["clip"], error);
                 if (c == nullptr) return {};
                 const auto at = te::TimePosition::fromSeconds ((double) in["time_seconds"]);
                 const auto range = c->getPosition().time;
                 if (at <= range.getStart() + te::TimeDuration::fromSeconds (0.001) || at >= range.getEnd() - te::TimeDuration::fromSeconds (0.001))
                 { error = "That time is not inside the clip, which runs from " + juce::String (range.getStart().inSeconds(), 3) + " to " + juce::String (range.getEnd().inSeconds(), 3) + " s."; return {}; }
                 auto* t = daw::trackAt (e, (int) in["track"]);
                 const int before = t->getClips().size();
                 te::SelectableList l;
                 l.add (c);
                 te::splitClips (l, at);
                 if (t->getClips().size() != before + 1) { error = "The clip could not be cut there."; return {}; }
                 return object ({ { "clips_on_track", t->getClips().size() }, { "cut_at_seconds", daw::round3 (at.inSeconds()) } });
             },
             [] (te::Edit& e, const juce::var& in) { return daw::clipName (e, (int) in["track"], (int) in["clip"]) + ": cut at " + juce::String ((double) in["time_seconds"], 3) + " s"; });

        //==============================================================================
        // tracks and sends
        add ("add_track", "Add an audio track at the end, with a name; or, with bus true, a bus that tracks can be sent to with set_send.",
             Kind::changes, { { "name", "string", "The track's name", true }, { "bus", "boolean", "True for a bus (an aux return) instead of an audio track" } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 const auto name = in["name"].toString().trim();
                 if ((bool) in.getProperty ("bus", false))
                 {
                     auto* bus = tonkori::routing::createBus (e, name);
                     if (bus == nullptr) { error = "The session has as many buses as it can hold."; return {}; }
                     return object ({ { "track", te::getAudioTracks (e).indexOf (bus) + 1 }, { "name", bus->getName() }, { "is_bus", true } });
                 }
                 auto audio = te::getAudioTracks (e);
                 auto all = te::getAllTracks (e);
                 te::Track* after = audio.isEmpty() ? (all.isEmpty() ? nullptr : all.getLast()) : static_cast<te::Track*> (audio.getLast());
                 auto t = e.insertNewAudioTrack (te::TrackInsertPoint (nullptr, after), nullptr);
                 if (t == nullptr) { error = "The track could not be added."; return {}; }
                 if (name.isNotEmpty()) t->setName (name);
                 return object ({ { "track", te::getAudioTracks (e).indexOf (t.get()) + 1 }, { "name", t->getName() }, { "is_bus", false } });
             },
             [] (te::Edit&, const juce::var& in) { return juce::String ((bool) in.getProperty ("bus", false) ? "Add a bus" : "Add a track") + " called \"" + in["name"].toString() + "\""; });

        add ("set_send", "Send a track to a bus at a level, or change the level of the send it has. The bus is one of the session's buses (session_overview marks them is_bus), by name or by its number among the buses; or any other track, by name.",
             Kind::changes, { { "track", "integer", "Track number from 1", true }, { "bus", "string", "The bus's name, or its number among the buses from 1", true },
                              { "level_db", "number", "Send level, -60 to 12 dB", true }, { "pre_fader", "boolean", "For a new send: before the fader (true) or after it (false, the default)" } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* t = daw::trackAt (e, (int) in["track"]);
                 if (t == nullptr) { error = "There is no track " + in["track"].toString() + "."; return {}; }
                 auto* bus = daw::busNamed (e, in["bus"]);
                 if (bus == nullptr)
                 {
                     juce::StringArray names;
                     for (auto* b : tonkori::routing::buses (e)) names.add (b->getName());
                     error = names.isEmpty() ? juce::String ("This session has no buses yet.") : "There is no bus called " + in["bus"].toString() + ". The buses are: " + names.joinIntoString (", ") + ".";
                     return {};
                 }
                 if (bus == t) { error = "A bus cannot be sent to itself."; return {}; }
                 if (tonkori::routing::feeds (*bus, *t)) { error = bus->getName() + " already reaches " + t->getName() + ", so this send would be a loop."; return {}; }
                 const float level = (float) juce::jlimit (-60.0, 12.0, (double) in["level_db"]);
                 auto* send = tonkori::routing::sendTo (*t, *bus, (bool) in.getProperty ("pre_fader", false), level);
                 if (send == nullptr) { error = t->getName() + " has no room for a send: its chain is full."; return {}; }
                 if (std::abs (send->getGainDb() - level) > 0.005f)
                     if (auto gain = send->getAutomatableParameterByID ("send level")) daw::setParam (e, gain, gain->getValueRange().clipValue (te::decibelsToVolumeFaderPosition (level)));
                 if (std::abs (send->getGainDb() - level) > 0.05f) send->setGainDb (level);
                 return object ({ { "track", t->getName() }, { "bus", bus->getName() }, { "level_db", daw::round2 (send->getGainDb()) } });
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 auto* bus = daw::busNamed (e, in["bus"]);
                 return daw::channelName (e, (int) in["track"]) + ": send to " + (bus != nullptr ? bus->getName() : in["bus"].toString()) + " at " + juce::String ((double) in["level_db"], 1) + " dB";
             });

        //==============================================================================
        // the loop and the transport (they move what is heard, not the session: there is nothing for Undo to undo)
        add ("set_loop", "Set the loop: its range in seconds, and whether it is on. measure_mix measures the loop when it is on, so this is how to measure one passage.",
             Kind::changes, { { "on", "boolean", "Loop on or off", true }, { "start_seconds", "number", "Loop start" }, { "end_seconds", "number", "Loop end" } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto& tr = e.getTransport();
                 if (in.hasProperty ("start_seconds") && in.hasProperty ("end_seconds"))
                 {
                     const double a = juce::jmax (0.0, (double) in["start_seconds"]), b = (double) in["end_seconds"];
                     if (b - a < 0.05) { error = "The loop's end must come after its start."; return {}; }
                     tr.setLoopRange ({ te::TimePosition::fromSeconds (a), te::TimePosition::fromSeconds (b) });
                 }
                 tr.looping = (bool) in["on"];
                 const auto r = tr.getLoopRange();
                 return object ({ { "on", tr.looping.get() }, { "start_seconds", daw::round3 (r.getStart().inSeconds()) }, { "end_seconds", daw::round3 (r.getEnd().inSeconds()) } });
             },
             [] (te::Edit&, const juce::var& in)
             {
                 return juce::String ((bool) in["on"] ? "Loop on" : "Loop off")
                        + (in.hasProperty ("start_seconds") && in.hasProperty ("end_seconds") ? ", " + juce::String ((double) in["start_seconds"], 2) + " to " + juce::String ((double) in["end_seconds"], 2) + " s" : juce::String());
             });

        add ("transport", "Play, stop, or go to a time.",
             Kind::changes, { { "action", "string", "play, stop or locate", true }, { "time_seconds", "number", "For locate (and optionally play): where" } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto& tr = e.getTransport();
                 const auto action = in["action"].toString().trim().toLowerCase();
                 if (action != "play" && action != "stop" && action != "locate") { error = "The action is one of: play, stop, locate."; return {}; }
                 if (in.hasProperty ("time_seconds")) tr.setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, (double) in["time_seconds"])));
                 else if (action == "locate") { error = "Locate needs time_seconds."; return {}; }
                 if (action == "play") tr.play (false);
                 if (action == "stop") tr.stop (false, false);
                 return object ({ { "playing", action == "play" }, { "at_seconds", daw::round3 (tr.getPosition().inSeconds()) } });
             },
             [] (te::Edit&, const juce::var& in)
             {
                 const auto action = in["action"].toString().trim().toLowerCase();
                 return (action == "play" ? juce::String ("Play") : action == "stop" ? juce::String ("Stop") : juce::String ("Go"))
                        + (in.hasProperty ("time_seconds") ? (action == "play" ? " from " : action == "stop" ? " at " : " to ") + juce::String ((double) in["time_seconds"], 2) + " s" : juce::String());
             });

        //==============================================================================
        // MIDI
        add ("midi_notes", "The notes of one MIDI clip: pitch (MIDI number and name, 60 = C4 as in the MIDI editor), start and length in beats from the clip's start, velocity. At most 400 are listed.",
             Kind::reads, { { "track", "integer", "Track number from 1", true }, { "clip", "integer", "Clip number from 1", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* m = dynamic_cast<te::MidiClip*> (daw::clipAt (e, (int) in["track"], (int) in["clip"], error));
                 if (m == nullptr) { if (error.isEmpty()) error = "That clip is audio, not MIDI."; return {}; }
                 juce::Array<juce::var> notes;
                 const auto& all = m->getSequence().getNotes();
                 for (auto* n : all)
                 {
                     if (notes.size() >= 400) break;
                     notes.add (object ({ { "pitch", n->getNoteNumber() }, { "name", daw::pitchName (n->getNoteNumber()) },
                                          { "start_beats", daw::round3 (n->getStartBeat().inBeats()) }, { "length_beats", daw::round3 (n->getLengthBeats().inBeats()) }, { "velocity", n->getVelocity() } }));
                 }
                 return object ({ { "clip", m->getName() }, { "notes_in_clip", all.size() }, { "notes", juce::var (notes) } });
             });

        add ("add_midi_note", "Add one note to a MIDI clip.",
             Kind::changes, { { "track", "integer", "Track number from 1", true }, { "clip", "integer", "Clip number from 1", true }, { "pitch", "integer", "MIDI note number, 0 to 127 (60 is middle C, named C4)", true },
                              { "start_beats", "number", "Start, in beats from the clip's start", true }, { "length_beats", "number", "Length in beats", true }, { "velocity", "integer", "1 to 127 (100 if left out)" } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* m = dynamic_cast<te::MidiClip*> (daw::clipAt (e, (int) in["track"], (int) in["clip"], error));
                 if (m == nullptr) { if (error.isEmpty()) error = "That clip is audio, not MIDI."; return {}; }
                 const int pitch = (int) in["pitch"];
                 if (pitch < 0 || pitch > 127) { error = "A MIDI pitch is 0 to 127."; return {}; }
                 const double start = juce::jmax (0.0, (double) in["start_beats"]), length = juce::jmax (0.01, (double) in["length_beats"]);
                 const int velocity = juce::jlimit (1, 127, (int) in.getProperty ("velocity", 100));
                 m->getSequence().addNote (pitch, te::BeatPosition::fromBeats (start), te::BeatDuration::fromBeats (length), velocity, 0, &e.getUndoManager());
                 return object ({ { "notes_in_clip", m->getSequence().getNotes().size() } });
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 return daw::clipName (e, (int) in["track"], (int) in["clip"]) + ": add " + daw::pitchName ((int) in["pitch"]) + " at beat "
                        + juce::String ((double) in["start_beats"], 2) + ", " + juce::String ((double) in["length_beats"], 2) + " beats long";
             });

        add ("transpose_midi_clip", "Move every note of a MIDI clip up or down by semitones.",
             Kind::changes, { { "track", "integer", "Track number from 1", true }, { "clip", "integer", "Clip number from 1", true }, { "semitones", "integer", "Up (positive) or down (negative), -48 to 48", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* m = dynamic_cast<te::MidiClip*> (daw::clipAt (e, (int) in["track"], (int) in["clip"], error));
                 if (m == nullptr) { if (error.isEmpty()) error = "That clip is audio, not MIDI."; return {}; }
                 const int by = juce::jlimit (-48, 48, (int) in["semitones"]);
                 int moved = 0, lowest = 127, highest = 0;
                 for (auto* n : m->getSequence().getNotes()) { lowest = juce::jmin (lowest, n->getNoteNumber()); highest = juce::jmax (highest, n->getNoteNumber()); }
                 if (! m->getSequence().getNotes().isEmpty() && (lowest + by < 0 || highest + by > 127)) { error = "That would take notes out of the MIDI range (0 to 127)."; return {}; }
                 for (auto* n : m->getSequence().getNotes()) { n->setNoteNumber (n->getNoteNumber() + by, &e.getUndoManager()); ++moved; }
                 return object ({ { "notes_moved", moved }, { "semitones", by } });
             },
             [] (te::Edit& e, const juce::var& in) { return daw::clipName (e, (int) in["track"], (int) in["clip"]) + ": transpose " + juce::String ((int) in["semitones"]) + " semitones"; });

        add ("remove_midi_notes", "Remove notes from a MIDI clip: all of them, or those of one pitch, or those starting within a range of beats. The person at the desk is always asked first.",
             Kind::removes, { { "track", "integer", "Track number from 1", true }, { "clip", "integer", "Clip number from 1", true }, { "pitch", "integer", "Only this pitch" },
                              { "from_beats", "number", "Only notes starting at or after this beat" }, { "to_beats", "number", "Only notes starting before this beat" } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* m = dynamic_cast<te::MidiClip*> (daw::clipAt (e, (int) in["track"], (int) in["clip"], error));
                 if (m == nullptr) { if (error.isEmpty()) error = "That clip is audio, not MIDI."; return {}; }
                 juce::Array<te::MidiNote*> gone;
                 for (auto* n : m->getSequence().getNotes())
                 {
                     const double at = n->getStartBeat().inBeats();
                     if (in.hasProperty ("pitch") && n->getNoteNumber() != (int) in["pitch"]) continue;
                     if (in.hasProperty ("from_beats") && at < (double) in["from_beats"]) continue;
                     if (in.hasProperty ("to_beats") && at >= (double) in["to_beats"]) continue;
                     gone.add (n);
                 }
                 for (auto* n : gone) m->getSequence().removeNote (*n, &e.getUndoManager());
                 return object ({ { "removed", gone.size() }, { "notes_in_clip", m->getSequence().getNotes().size() } });
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 juce::StringArray which;
                 if (in.hasProperty ("pitch")) which.add ("of pitch " + daw::pitchName ((int) in["pitch"]));
                 if (in.hasProperty ("from_beats") || in.hasProperty ("to_beats"))
                     which.add ("starting from beat " + juce::String ((double) in.getProperty ("from_beats", 0.0), 2) + (in.hasProperty ("to_beats") ? " to " + juce::String ((double) in["to_beats"], 2) : juce::String()));
                 return daw::clipName (e, (int) in["track"], (int) in["clip"]) + ": remove " + (which.isEmpty() ? juce::String ("all its notes") : "the notes " + which.joinIntoString (", "));
             });

        add ("remove_clip", "Remove one clip from its track. The person at the desk is always asked first.",
             Kind::removes, { { "track", "integer", "Track number from 1", true }, { "clip", "integer", "Clip number from 1", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* c = daw::clipAt (e, (int) in["track"], (int) in["clip"], error);
                 if (c == nullptr) return {};
                 const auto name = c->getName();
                 c->removeFromParent();
                 return object ({ { "removed", name } });
             },
             [] (te::Edit& e, const juce::var& in) { return "Remove " + daw::clipName (e, (int) in["track"], (int) in["clip"]); });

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

        //==============================================================================
        // Phase 2 (reach): one track whole, routing, presets, automation, fades, tempo, markers, freezing, one track measured
        add ("track_detail", "One track whole: name, fader, pan, mute, solo, frozen, its output and folder, its inserts (with the preset last loaded on Tonkori's own), its sends, "
                             "its clips (number, name, kind, start and length in seconds; the first 100) and which of its parameters are automated.",
             Kind::reads, { { "track", "integer", "Track number from 1", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* t = daw::trackAt (e, (int) in["track"]);
                 if (t == nullptr) { error = "There is no track " + in["track"].toString() + "."; return {}; }
                 auto* vol = t->getVolumePlugin();
                 juce::Array<juce::var> clips;
                 int n = 0;
                 for (auto* c : daw::clipsInOrder (*t))
                 {
                     if (clips.size() >= 100) break;
                     clips.add (object ({ { "number", ++n }, { "name", c->getName() }, { "kind", dynamic_cast<te::MidiClip*> (c) != nullptr ? "midi" : "audio" },
                                          { "start_seconds", daw::round3 (c->getPosition().getStart().inSeconds()) }, { "length_seconds", daw::round3 (c->getPosition().getLength().inSeconds()) } }));
                 }
                 auto* folder = t->getParentFolderTrack();
                 return object ({ { "number", (int) in["track"] }, { "name", t->getName() }, { "is_bus", tonkori::routing::isBus (*t) },
                                  { "fader_db", vol != nullptr ? daw::round2 (vol->getVolumeDb()) : 0.0 }, { "pan", vol != nullptr ? daw::round2 (vol->getPan()) : 0.0 },
                                  { "muted", t->isMuted (false) }, { "soloed", t->isSolo (false) }, { "frozen", tonkori::power::isFrozen (*t) },
                                  { "output", tonkori::routing::currentDestination (*t) }, { "folder", folder != nullptr ? folder->getName() : juce::String() },
                                  { "inserts", daw::insertDetail (t->pluginList) }, { "sends", daw::sendList (*t) },
                                  { "clips_on_track", t->getClips().size() }, { "clips", juce::var (clips) }, { "automated", daw::automatedList (*t) } });
             });

        add ("routing", "Where every track goes: its output (Master, a bus, another track, or a hardware output), the folder it is in, and its sends; and the outputs a track can be given with set_output (any other track too, by its name).",
             Kind::reads, {},
             [] (te::Edit& e, const juce::var&, juce::String&) -> juce::var
             {
                 juce::Array<juce::var> tracks, destinations;
                 int n = 0;
                 for (auto* t : te::getAudioTracks (e))
                 {
                     auto* folder = t->getParentFolderTrack();
                     tracks.add (object ({ { "number", ++n }, { "name", t->getName() }, { "is_bus", tonkori::routing::isBus (*t) },
                                           { "output", tonkori::routing::currentDestination (*t) }, { "folder", folder != nullptr ? folder->getName() : juce::String() },
                                           { "sends", daw::sendList (*t) } }));
                 }
                 destinations.add ("Master");
                 for (auto* b : tonkori::routing::buses (e)) destinations.add (b->getName());
                 auto& dm = e.engine.getDeviceManager();
                 for (int i = 0; i < dm.getNumWaveOutDevices(); ++i)
                     if (auto* d = dm.getWaveOutDevice (i); d != nullptr && d->isEnabled()) destinations.add ("Out: " + d->getName());
                 return object ({ { "tracks", juce::var (tracks) }, { "destinations", juce::var (destinations) } });
             });

        add ("set_output", "Send a track's output somewhere else: Master, a bus or any other track by its name (routing lists them), or a hardware output (\"Out: \" and its name).",
             Kind::changes, { { "track", "integer", "Track number from 1", true }, { "to", "string", "Master, a bus's or a track's name, or a hardware output", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* t = daw::trackAt (e, (int) in["track"]);
                 if (t == nullptr) { error = "There is no track " + in["track"].toString() + "."; return {}; }
                 const auto wanted = in["to"].toString().trim();
                 juce::StringArray labels;
                 for (auto& d : tonkori::routing::destinationsFor (*t))
                 {
                     if (d.track == nullptr || tonkori::routing::isBus (*d.track)) labels.add (d.label);
                     if (d.label.equalsIgnoreCase (wanted) || d.label.equalsIgnoreCase ("Out: " + wanted))
                     {
                         tonkori::routing::setDestination (*t, d);
                         return object ({ { "track", t->getName() }, { "output", tonkori::routing::currentDestination (*t) } });
                     }
                 }
                 error = "There is no output called " + wanted + ". " + t->getName() + " can go to: " + labels.joinIntoString (", ") + ", or another track that does not reach it already.";
                 return {};
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 juce::String label = in["to"].toString().trim();
                 if (auto* t = daw::trackAt (e, (int) in["track"]))
                     for (auto& d : tonkori::routing::destinationsFor (*t))
                         if (d.label.equalsIgnoreCase (label) || d.label.equalsIgnoreCase ("Out: " + label)) label = d.label;
                 return daw::channelName (e, (int) in["track"]) + ": output to " + label;
             });

        add ("find_presets", "Search the factory presets of Tonkori's own processors. Each has a category, a description of what it does and the basis it rests on (a measurement, a standard, "
                             "a common practice). Give words to find, a processor, a category, or any of them; with none, the categories and processors are listed. At most 25 are returned.",
             Kind::reads, { { "query", "string", "Words that must all appear in a preset's name, category, description, basis or tags" },
                            { "processor", "string", "Only this processor, by its name as in the Plug-ins menu" }, { "category", "string", "Only this category" } },
             [] (te::Edit&, const juce::var& in, juce::String& error) -> juce::var
             {
                 const auto query = in.getProperty ("query", {}).toString().trim();
                 const auto processor = in.getProperty ("processor", {}).toString().trim();
                 const auto category = in.getProperty ("category", {}).toString().trim();
                 auto nameOf = [] (const juce::String& id) { for (auto& fx : tonkori::fx::catalogue()) if (fx.info.id == id) return fx.info.name; return id; };
                 const auto ids = tonkori::fx::presetFileIds();
                 if (query.isEmpty() && processor.isEmpty() && category.isEmpty())
                 {
                     juce::Array<juce::var> cats, procs;
                     for (auto& c : tonkori::fx::presetCategories()) cats.add (c);
                     for (auto& id : ids) procs.add (object ({ { "processor", nameOf (id) }, { "presets", (int) tonkori::fx::libraryPresets (id).size() } }));
                     return object ({ { "categories", juce::var (cats) }, { "processors", juce::var (procs) } });
                 }
                 juce::String onlyId;
                 if (processor.isNotEmpty())
                 {
                     juce::StringArray names;
                     for (auto& id : ids) { names.add (nameOf (id)); if (nameOf (id).equalsIgnoreCase (processor) || id.equalsIgnoreCase (processor)) onlyId = id; }
                     if (onlyId.isEmpty()) { error = "No processor called " + processor + " has factory presets. Those that do: " + names.joinIntoString (", ") + "."; return {}; }
                 }
                 const auto words = juce::StringArray::fromTokens (query, " ,", "\"");
                 juce::Array<juce::var> results;
                 int matches = 0;
                 for (auto& id : ids)
                 {
                     if (onlyId.isNotEmpty() && id != onlyId) continue;
                     for (auto& pr : tonkori::fx::libraryPresets (id))
                     {
                         if (category.isNotEmpty() && ! pr.category.equalsIgnoreCase (category)) continue;
                         const auto text = pr.name + " " + pr.category + " " + pr.description + " " + pr.basis + " " + pr.tags.joinIntoString (" ");
                         bool all = true;
                         for (auto& w : words) if (w.isNotEmpty() && ! text.containsIgnoreCase (w)) { all = false; break; }
                         if (! all) continue;
                         if (++matches > 25) continue;
                         results.add (object ({ { "processor", nameOf (id) }, { "preset", pr.name }, { "category", pr.category }, { "description", pr.description },
                                                { "basis", pr.basis.length() > 240 ? pr.basis.substring (0, 237) + "..." : pr.basis }, { "tags", pr.tags.joinIntoString (", ") } }));
                     }
                 }
                 auto o = object ({ { "matches", matches }, { "results", juce::var (results) } });
                 if (matches == 0) o.getDynamicObject()->setProperty ("hint", "No preset matches. Try fewer words, or only a processor or a category.");
                 return o;
             });

        add ("apply_preset", "Load a factory preset into one of Tonkori's own processors on an insert: every setting is set as the preset has it (the rest to their defaults), in one Undo step. "
                             "Find the preset's name with find_presets.",
             Kind::changes, { { "track", "integer", "Track number from 1, or 0 for the master", true }, { "slot", "integer", "Insert number from 1", true },
                              { "preset", "string", "The preset's name, as find_presets gives it", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* p = daw::insertAt (e, (int) in["track"], (int) in["slot"], error);
                 if (p == nullptr) return {};
                 auto* proc = daw::ownProcessor (p);
                 if (proc == nullptr) { error = p->getName() + " is not one of Tonkori's own processors: only those have factory presets."; return {}; }
                 const auto wanted = in["preset"].toString().trim();
                 const auto all = proc->factoryPresets();
                 const tonkori::fx::Preset* chosen = nullptr;
                 for (auto& pr : all) if (pr.answersTo (wanted)) { chosen = &pr; break; }
                 if (chosen == nullptr) for (auto& pr : all) if (pr.name.equalsIgnoreCase (wanted)) { chosen = &pr; break; }
                 if (chosen == nullptr)
                 {
                     juce::StringArray names;
                     for (auto& pr : all) if (names.size() < 80) names.add (pr.name);
                     error = all.empty() ? p->getName() + " has no factory presets." : p->getName() + " has no preset called " + wanted + ". Its presets are: " + names.joinIntoString (", ") + ".";
                     return {};
                 }
                 int changed = 0;
                 for (auto* prm : proc->getParameters())
                     if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm); rp != nullptr && rp->getParameterID() != "bypass")
                     {
                         auto it = chosen->values.find (rp->getParameterID());
                         const float target = it != chosen->values.end() ? rp->convertTo0to1 (it->second) : rp->getDefaultValue();
                         if (std::abs (rp->getValue() - target) < 1.0e-6f) continue;
                         if (auto ap = p->getAutomatableParameterByID (rp->getParameterID())) { daw::setParam (e, ap, target); ++changed; }
                         else rp->setValueNotifyingHost (target);                // not one the engine shows (none today): set, but not undoable
                     }
                 proc->markPreset (chosen->name, "Factory");
                 return object ({ { "plugin", p->getName() }, { "preset", chosen->name }, { "settings_changed", changed }, { "description", chosen->description } });
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 juce::String error;
                 auto* p = daw::insertAt (e, (int) in["track"], (int) in["slot"], error);
                 return daw::channelName (e, (int) in["track"]) + ", " + (p != nullptr ? p->getName() : "insert " + in["slot"].toString()) + ": preset \"" + in["preset"].toString().trim() + "\"";
             });

        add ("automation", "A parameter's automation curve as points (time in seconds, value as the parameter shows it), at most 300. Without a parameter, the track's automated parameters are listed. "
                           "Without a slot the parameter is the track's own volume or pan; with a slot, an insert's parameter by its name.",
             Kind::reads, { { "track", "integer", "Track number from 1", true }, { "slot", "integer", "Insert number from 1 (leave out for volume or pan)" },
                            { "parameter", "string", "volume, pan, or the insert's parameter as plugin_parameters names it" } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* t = daw::trackAt (e, (int) in["track"]);
                 if (t == nullptr) { error = "There is no track " + in["track"].toString() + "."; return {}; }
                 if (! in.hasProperty ("parameter") || in["parameter"].toString().trim().isEmpty())
                     return object ({ { "track", t->getName() }, { "automated", daw::automatedList (*t) } });
                 auto* p = daw::parameterNamed (e, (int) in["track"], (int) in.getProperty ("slot", 0), in["parameter"].toString(), error);
                 if (p == nullptr) return {};
                 auto& c = p->getCurve();
                 juce::Array<juce::var> points;
                 for (int i = 0; i < c.getNumPoints() && points.size() < 300; ++i)
                     points.add (object ({ { "time_seconds", daw::round3 (c.getPointTime (i).inSeconds()) }, { "value", p->valueToString (c.getPointValue (i)) } }));
                 return object ({ { "parameter", tonkori::automation::displayName (*p) }, { "slot", daw::slotOf (*t, *p) }, { "points_in_curve", c.getNumPoints() },
                                  { "points", juce::var (points) }, { "now", p->getCurrentValueAsString() } });
             });

        add ("draw_automation", "Draw automation on a parameter, in one Undo step: either points (each a time in seconds and a value as the parameter shows it, for example -6 for a fader in dB; "
                                "the points already between the first and the last are replaced), or a straight ramp from one value to another between two times (the curve outside it is kept).",
             Kind::changes, {},
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* p = daw::parameterNamed (e, (int) in["track"], (int) in.getProperty ("slot", 0), in["parameter"].toString(), error);
                 if (p == nullptr) return {};
                 auto* um = &e.getUndoManager();
                 auto valueOf = [&] (const juce::var& v) -> std::optional<float>
                 {
                     auto r = tonkori::automation::valueFromText (*p, v.toString());
                     if (! r) error = v.toString() + " is not a value " + tonkori::automation::displayName (*p) + " can take; it reads like " + p->getCurrentValueAsString() + ".";
                     return r;
                 };
                 if (auto* list = in["points"].getArray(); list != nullptr && ! list->isEmpty())
                 {
                     std::vector<std::pair<double, float>> pts;
                     for (auto& pt : *list)
                     {
                         auto v = valueOf (pt["value"]);
                         if (! v) return {};
                         pts.push_back ({ juce::jmax (0.0, (double) pt["time_seconds"]), *v });
                     }
                     std::stable_sort (pts.begin(), pts.end(), [] (auto& a, auto& b) { return a.first < b.first; });
                     const te::TimeRange span (te::TimePosition::fromSeconds (pts.front().first), te::TimePosition::fromSeconds (pts.back().first));
                     p->getCurve().removePointsInRegion (span.expanded (te::TimeDuration::fromSeconds (1.0e-6)), um);
                     for (auto& [t, v] : pts) tonkori::automation::addPoint (*p, te::TimePosition::fromSeconds (t), v, um);
                     return object ({ { "parameter", tonkori::automation::displayName (*p) }, { "points", (int) pts.size() }, { "points_in_curve", p->getCurve().getNumPoints() } });
                 }
                 if (! (in.hasProperty ("from_seconds") && in.hasProperty ("to_seconds") && in.hasProperty ("from_value") && in.hasProperty ("to_value")))
                 { error = "Give points, or a ramp: from_seconds, to_seconds, from_value and to_value."; return {}; }
                 const double a = juce::jmax (0.0, (double) in["from_seconds"]), b = (double) in["to_seconds"];
                 if (b - a < 0.002) { error = "The ramp's end must come after its start."; return {}; }
                 auto from = valueOf (in["from_value"]);
                 if (! from) return {};
                 auto to = valueOf (in["to_value"]);
                 if (! to) return {};
                 tonkori::automation::ramp (*p, { te::TimePosition::fromSeconds (a), te::TimePosition::fromSeconds (b) }, *from, *to, um);
                 return object ({ { "parameter", tonkori::automation::displayName (*p) }, { "points", 2 }, { "points_in_curve", p->getCurve().getNumPoints() } });
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 juce::String error;
                 auto* p = daw::parameterNamed (e, (int) in["track"], (int) in.getProperty ("slot", 0), in["parameter"].toString(), error);
                 const auto who = p != nullptr ? daw::parameterLabel (e, (int) in["track"], *p) : daw::channelName (e, (int) in["track"]) + ", " + in["parameter"].toString();
                 if (auto* list = in["points"].getArray(); list != nullptr && ! list->isEmpty())
                 {
                     double lo = 1.0e9, hi = -1.0e9;
                     for (auto& pt : *list) { lo = juce::jmin (lo, (double) pt["time_seconds"]); hi = juce::jmax (hi, (double) pt["time_seconds"]); }
                     return who + ": " + juce::String (list->size()) + (list->size() == 1 ? " point at " + juce::String (lo, 2) + " s" : " points from " + juce::String (lo, 2) + " to " + juce::String (hi, 2) + " s");
                 }
                 return who + ": ramp from " + in["from_value"].toString() + " to " + in["to_value"].toString() + ", " + juce::String ((double) in["from_seconds"], 2) + " to " + juce::String ((double) in["to_seconds"], 2) + " s";
             });
        {
            auto pointItem = object ({ { "type", "object" }, { "properties", object ({ { "time_seconds", object ({ { "type", "number" }, { "description", "When, in seconds from the start" } }) },
                                                                                        { "value", object ({ { "type", "string" }, { "description", "The value as the parameter shows it, for example -6 or 2.5 kHz" } }) } }) },
                                       { "required", array ({ "time_seconds", "value" }) } });
            auto schemaOf = schema ({ { "track", "integer", "Track number from 1", true }, { "slot", "integer", "Insert number from 1 (leave out for volume or pan)" },
                                      { "parameter", "string", "volume, pan, or the insert's parameter as plugin_parameters names it", true },
                                      { "from_seconds", "number", "Ramp: where it starts" }, { "to_seconds", "number", "Ramp: where it ends" },
                                      { "from_value", "string", "Ramp: the value it starts at" }, { "to_value", "string", "Ramp: the value it ends at" } });
            schemaOf["properties"].getDynamicObject()->setProperty ("points", object ({ { "type", "array" }, { "description", "Points to draw" }, { "items", pointItem } }));
            tools.back().inputSchema = schemaOf;
        }

        add ("clear_automation", "Remove a parameter's automation: all of it, or the points between two times. The person at the desk is always asked first.",
             Kind::removes, { { "track", "integer", "Track number from 1", true }, { "slot", "integer", "Insert number from 1 (leave out for volume or pan)" },
                              { "parameter", "string", "volume, pan, or the insert's parameter", true }, { "from_seconds", "number", "Only from here" }, { "to_seconds", "number", "Only to here" } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* p = daw::parameterNamed (e, (int) in["track"], (int) in.getProperty ("slot", 0), in["parameter"].toString(), error);
                 if (p == nullptr) return {};
                 auto& c = p->getCurve();
                 const int before = c.getNumPoints();
                 if (in.hasProperty ("from_seconds") || in.hasProperty ("to_seconds"))
                     c.removePointsInRegion ({ te::TimePosition::fromSeconds (juce::jmax (0.0, (double) in.getProperty ("from_seconds", 0.0))),
                                               te::TimePosition::fromSeconds ((double) in.getProperty ("to_seconds", 1.0e7)) }, &e.getUndoManager());
                 else
                     c.removePointsInRegion ({ te::TimePosition(), te::TimePosition::fromSeconds (1.0e9) }, &e.getUndoManager());
                 return object ({ { "parameter", tonkori::automation::displayName (*p) }, { "removed_points", before - c.getNumPoints() }, { "points_in_curve", c.getNumPoints() } });
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 juce::String error;
                 auto* p = daw::parameterNamed (e, (int) in["track"], (int) in.getProperty ("slot", 0), in["parameter"].toString(), error);
                 const auto who = p != nullptr ? daw::parameterLabel (e, (int) in["track"], *p) : daw::channelName (e, (int) in["track"]) + ", " + in["parameter"].toString();
                 if (in.hasProperty ("from_seconds") || in.hasProperty ("to_seconds"))
                     return who + ": remove its automation from " + juce::String ((double) in.getProperty ("from_seconds", 0.0), 2) + " to "
                            + (in.hasProperty ("to_seconds") ? juce::String ((double) in["to_seconds"], 2) + " s" : juce::String ("the end"));
                 return who + ": remove its automation";
             });

        add ("set_fade", "Set an audio clip's fade in or out: its length in milliseconds, its shape, or both. Shapes: linear, equal_power, s_curve, exponential, db_linear.",
             Kind::changes, { { "track", "integer", "Track number from 1", true }, { "clip", "integer", "Clip number from 1", true }, { "which", "string", "in or out", true },
                              { "length_ms", "number", "The fade's length in milliseconds" }, { "shape", "string", "linear, equal_power, s_curve, exponential or db_linear" } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* c = daw::clipAt (e, (int) in["track"], (int) in["clip"], error);
                 if (c == nullptr) return {};
                 auto* a = dynamic_cast<te::AudioClipBase*> (c);
                 if (a == nullptr) { error = "That clip is MIDI: it has no fades."; return {}; }
                 const auto which = in["which"].toString().trim().toLowerCase();
                 if (which != "in" && which != "out") { error = "which is in or out."; return {}; }
                 const bool isIn = which == "in";
                 juce::String shapeKey;
                 if (in.hasProperty ("shape"))
                 {
                     const auto wanted = in["shape"].toString().trim().toLowerCase().replace (" ", "_").replace ("-", "_");
                     juce::StringArray names;
                     const char* internal = nullptr;
                     for (auto& [ours, theirs] : daw::fadeShapes()) { names.add (ours); if (wanted == ours) { internal = theirs; shapeKey = ours; } }
                     if (internal == nullptr) { error = "There is no fade shape called " + in["shape"].toString() + ". The shapes are: " + names.joinIntoString (", ") + "."; return {}; }
                     tonkori::fades::setSpec (*a, isIn, tonkori::FadeSpec::fromString (internal));
                 }
                 if (in.hasProperty ("length_ms")) tonkori::fades::setLength (*a, isIn, te::TimeDuration::fromSeconds (juce::jmax (0.0, (double) in["length_ms"]) * 0.001));
                 const auto spec = tonkori::fades::getSpec (*a, isIn);
                 juce::String shown;
                 for (auto& [ours, theirs] : daw::fadeShapes()) if (tonkori::FadeSpec::fromString (theirs).shape == spec.shape) shown = ours;
                 return object ({ { "clip", c->getName() }, { "which", which }, { "length_ms", daw::round2 ((isIn ? a->getFadeIn() : a->getFadeOut()).inSeconds() * 1000.0) },
                                  { "shape", shown.isNotEmpty() ? shown : juce::String ("custom") } });
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 juce::StringArray parts;
                 if (in.hasProperty ("length_ms")) parts.add (tonkori::numbers::upTo ((double) in["length_ms"], 1) + " ms");
                 if (in.hasProperty ("shape")) parts.add (in["shape"].toString().trim().toLowerCase());
                 return daw::clipName (e, (int) in["track"], (int) in["clip"]) + ": fade " + in["which"].toString().trim().toLowerCase() + " "
                        + (parts.isEmpty() ? juce::String ("unchanged") : parts.joinIntoString (", "));
             });

        add ("set_tempo", "Set the tempo in beats per minute (20 to 300): the session's tempo, or, if it changes tempo along the way, the tempo in effect at at_seconds.",
             Kind::changes, { { "bpm", "number", "Beats per minute, 20 to 300", true }, { "at_seconds", "number", "Which tempo, where the session changes tempo (the first if left out)" } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 const double bpm = (double) in["bpm"];
                 if (bpm < te::TempoSetting::minBPM || bpm > te::TempoSetting::maxBPM) { error = "A tempo is 20 to 300 BPM."; return {}; }
                 auto& t = e.tempoSequence.getTempoAt (te::TimePosition::fromSeconds (juce::jmax (0.0, (double) in.getProperty ("at_seconds", 0.0))));
                 t.setBpm (bpm);
                 return object ({ { "bpm", daw::round2 (t.getBpm()) }, { "tempo_changes", e.tempoSequence.getNumTempos() - 1 } });
             },
             [] (te::Edit&, const juce::var& in)
             {
                 return "Tempo to " + daw::bpmText ((double) in["bpm"]) + " BPM"
                        + ((double) in.getProperty ("at_seconds", 0.0) > 0.0 ? " at " + juce::String ((double) in["at_seconds"], 2) + " s" : juce::String());
             });

        add ("move_marker", "Move a marker, rename it, or both. The marker is found by its name or its number (from 1, in time order).",
             Kind::changes, { { "marker", "string", "The marker's name, or its number from 1", true }, { "time_seconds", "number", "Where it goes" }, { "name", "string", "Its new name" } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* m = daw::markerNamed (e, in["marker"], error);
                 if (m == nullptr) return {};
                 if (in.hasProperty ("time_seconds")) m->setStart (te::TimePosition::fromSeconds (juce::jmax (0.0, (double) in["time_seconds"])), false, true);
                 if (in.hasProperty ("name") && in["name"].toString().trim().isNotEmpty()) m->setName (in["name"].toString().trim());
                 return object ({ { "marker", m->getName() }, { "time_seconds", daw::round2 (m->getPosition().getStart().inSeconds()) } });
             },
             [] (te::Edit& e, const juce::var& in)
             {
                 juce::String error;
                 auto* m = daw::markerNamed (e, in["marker"], error);
                 juce::String line = "Marker \"" + (m != nullptr ? m->getName() : in["marker"].toString()) + "\"";
                 if (in.hasProperty ("time_seconds")) line << " to " << juce::String ((double) in["time_seconds"], 2) << " s";
                 if (in.hasProperty ("name")) line << (in.hasProperty ("time_seconds") ? ", " : ": ") << "rename to \"" << in["name"].toString().trim() << "\"";
                 return line;
             });

        add ("freeze_track", "Freeze a track (render it with its inserts, so they no longer run and the computer is spared) or unfreeze it. Undo does not unfreeze: call this with frozen false.",
             Kind::changes, { { "track", "integer", "Track number from 1", true }, { "frozen", "boolean", "True to freeze, false to unfreeze", true } },
             [] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* t = daw::trackAt (e, (int) in["track"]);
                 if (t == nullptr) { error = "There is no track " + in["track"].toString() + "."; return {}; }
                 const auto problem = tonkori::power::setFrozen (*t, (bool) in["frozen"]);
                 if (problem.isNotEmpty()) { error = t->getName() + " could not be " + ((bool) in["frozen"] ? "frozen: " : "unfrozen: ") + problem + "."; return {}; }
                 return object ({ { "track", t->getName() }, { "frozen", tonkori::power::isFrozen (*t) } });
             },
             [] (te::Edit& e, const juce::var& in) { return juce::String ((bool) in["frozen"] ? "Freeze " : "Unfreeze ") + daw::channelName (e, (int) in["track"]); });

        add ("measure_track", "Render one track alone (its clips through its own inserts, fader and pan; without the other tracks and without the master's inserts) over the loop if the loop is on, "
                              "or the whole session, and measure it on this Mac: the same figures as measure_mix. A bus is not measured alone, as what reaches it comes from other tracks. "
                              "Takes a few seconds. No audio is sent anywhere, only these numbers.",
             Kind::reads, { { "track", "integer", "Track number from 1", true } },
             [render, analyse] (te::Edit& e, const juce::var& in, juce::String& error) -> juce::var
             {
                 auto* t = daw::trackAt (e, (int) in["track"]);
                 if (t == nullptr) { error = "There is no track " + in["track"].toString() + "."; return {}; }
                 if (tonkori::routing::isBus (*t))
                 { error = t->getName() + " is a bus: what reaches it comes from other tracks, so it is not measured alone. Measure the tracks sent to it with measure_track, or the mix with measure_mix."; return {}; }
                 juce::String what;
                 const auto range = daw::measuredRange (e, what);
                 if (range.getLength().inSeconds() < 0.2) { error = "There is nothing to measure yet."; return {}; }
                 const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tonkori-measure-track-" + juce::String (juce::Random::getSystemRandom().nextInt (1000000)) + ".wav");
                 juce::Array<te::Track*> only;
                 only.add (t);
                 const auto out = render (e, range, only, temp);
                 if (! out.existsAsFile()) { error = t->getName() + " could not be rendered."; return {}; }
                 tonkori::mix::Figures f;
                 const bool ok = analyse (e, out, f);
                 out.deleteFile();
                 temp.deleteFile();
                 if (! ok) { error = "Stopped."; return {}; }
                 auto v = tonkori::mix::toVar (f);
                 v.getDynamicObject()->setProperty ("measured", t->getName() + " alone, " + what);
                 return v;
             });

        return tools;
    }
}
