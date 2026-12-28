#pragma once

#include "Sitting.h"
#include "../../ai/AiDawTools.h"

/*  The exam's desk (docs/prompts/TONKORI-LLM.md, item 22): sessions that are made for it, one afresh for each task, never
    the owner's own. They are real sessions of the engine's with the Assistant's real tools; what they hold is written
    down before and after as plain values (Exam.h, paths). Message thread, or the calls are taken there. */

namespace tonkori::llm::exam
{
    namespace te = tracktion;

    class ExamDesk
    {
    public:
        explicit ExamDesk (te::Engine& e) : engine (e)
        {
            folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tonkori-exam-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
            folder.createDirectory();
            sessions = juce::JSON::parse (juce::String::fromUTF8 (TonkoriLlmData::desk_json, TonkoriLlmData::desk_jsonSize))["sessions"];
        }
        ~ExamDesk() { jassert (edit == nullptr || *closed || juce::MessageManager::existsAndIsCurrentThread()); folder.deleteRecursively(); }

        /** On the message thread, before the engine goes or its window does: nothing more is done in a session, and whoever waits
            for that is let go. */
        void close() { if (planning) { ai::daw::endPlan(); planning = false; } *closed = true; edit = nullptr; }      // (a plan it is in the middle of ends with it)

        /** What the sitting is given: every call runs on the message thread and waits for it. */
        Desk desk()
        {
            Desk d;
            d.tools = ai::dawTools ([this] { return edit.get(); });
            // the exam is never heard: asked to play, its session says that it does, and the owner's interface is left alone
            for (auto& t : d.tools)
                if (t.name == "transport")
                    t.run = [this, real = t.run] (const juce::var& in, juce::String& error) -> juce::var
                    {
                        if (in["action"].toString().trim().toLowerCase() != "play") return real (in, error);
                        if (edit == nullptr) { error = "No session is open."; return {}; }
                        const auto at = in.hasProperty ("time_seconds") ? (double) in["time_seconds"] : edit->getTransport().getPosition().inSeconds();
                        return ai::object ({ { "playing", true }, { "at_seconds", ai::daw::round3 (at) } });
                    };
            d.open = [this] (const juce::String& name) { juce::String why; onMessageThread ([&] { why = open (name); }); return why; };
            d.now = [this] { juce::var v; onMessageThread ([&] { v = snapshot(); }); return v; };
            d.run = [this] (const ai::Tool& t, const juce::var& in, juce::String& error) { juce::var v; onMessageThread ([&] { v = t.run (in, error); }); return v; };
            d.describe = [this] (const juce::StringArray& plan) { onMessageThread ([&] { if (edit != nullptr) { ai::daw::beginPlan (*edit, plan); planning = true; } }); };
            d.end = [this] { onMessageThread ([this] { ai::daw::endPlan(); planning = false; }); };
            return d;
        }

        /** Makes one of the exam's sessions; empty, or what went wrong. */
        juce::String open (const juce::String& name)
        {
            const auto s = sessions[juce::Identifier (name)];
            if (! s.isObject()) return "there is no session called " + name;
            edit = nullptr;
            edit = te::createEmptyEdit (engine, folder.getChildFile (name + "-" + juce::String (++made) + ".tracktionedit"));
            if (edit == nullptr) return "the session could not be made";
            for (auto* t : te::getAudioTracks (*edit)) edit->deleteTrack (t);
            juce::String problem;
            const auto tools = ai::dawTools ([this] { return edit.get(); });
            auto call = [&] (const char* tool, juce::var in)
            {
                for (auto& t : tools) if (t.name == tool) { juce::String error; const auto out = t.run (in, error); if (error.isNotEmpty() && problem.isEmpty()) problem = juce::String (tool) + ": " + error; return out; }
                return juce::var();
            };
            call ("set_tempo", ai::object ({ { "bpm", s["tempo"] } }));
            if (auto* list = s["tracks"].getArray())
            {
                for (auto& t : *list) call ("add_track", ai::object ({ { "name", t["name"] }, { "bus", (bool) t["bus"] } }));
                for (auto& t : *list)
                {
                    const int n = numberOf (t["name"].toString());
                    auto* track = ai::daw::trackAt (*edit, n);
                    if (track == nullptr) { problem = "a track is missing: " + t["name"].toString(); break; }
                    call ("set_track", ai::object ({ { "track", n }, { "fader_db", t["fader_db"] }, { "pan", t.getProperty ("pan", 0.0) }, { "mute", (bool) t["muted"] } }));
                    if (auto* in = t["inserts"].getArray()) for (auto& p : *in) call ("add_insert", ai::object ({ { "track", n }, { "processor", p } }));
                    if (auto* off = t["bypassed"].getArray()) for (auto& slot : *off) call ("bypass_insert", ai::object ({ { "track", n }, { "slot", slot }, { "bypassed", true } }));
                    if (auto* to = t["sends"].getArray()) for (auto& x : *to) call ("set_send", ai::object ({ { "track", n }, { "bus", x[0] }, { "level_db", x[1] } }));
                    if (auto* clips = t["clips"].getArray()) for (auto& c : *clips) if (! addClip (*track, c) && problem.isEmpty()) problem = "a clip could not be made: " + c["name"].toString();
                }
            }
            if (auto* in = s["master"].getArray()) for (auto& p : *in) call ("add_insert", ai::object ({ { "track", 0 }, { "processor", p } }));
            if (auto* marks = s["markers"].getArray()) for (auto& m : *marks) call ("add_marker", ai::object ({ { "name", m[0] }, { "time_seconds", m[1] } }));
            edit->getUndoManager().clearUndoHistory();
            return problem;
        }

        juce::var snapshot() const
        {
            if (edit == nullptr) return {};
            auto put = [] (juce::DynamicObject& o, const juce::String& name, const juce::var& v)      // two of one name are told apart
            {
                auto n = name.replace ("/", "-");
                for (int i = 2; o.hasProperty (n); ++i) n = name + " (" + juce::String (i) + ")";
                o.setProperty (n, v);
            };
            auto insertsOf = [] (te::PluginList& list)
            {
                juce::DynamicObject::Ptr out = new juce::DynamicObject();
                int slot = 0;
                for (auto* p : ai::daw::inserts (list))
                {
                    juce::DynamicObject::Ptr values = new juce::DynamicObject();
                    int n = 0;
                    for (auto* a : p->getAutomatableParameters()) { if (++n > 80) break; if (a->getParameterName().isNotEmpty()) values->setProperty (a->getParameterName().replace ("/", "-"), a->getCurrentValueAsString()); }
                    out->setProperty (juce::String (++slot), ai::object ({ { "name", p->getName() }, { "bypassed", tonkori::bypass::isBypassed (*p) }, { "parameters", juce::var (values.get()) } }));
                }
                return juce::var (out.get());
            };
            juce::DynamicObject::Ptr tracks = new juce::DynamicObject(), markers = new juce::DynamicObject();
            for (auto* t : te::getAudioTracks (*edit))
            {
                juce::DynamicObject::Ptr clips = new juce::DynamicObject(), sends = new juce::DynamicObject();
                int n = 0;
                for (auto* c : ai::daw::clipsInOrder (*t))
                {
                    const auto at = c->getPosition();
                    auto o = ai::object ({ { "name", c->getName() }, { "start", ai::daw::round2 (at.getStart().inSeconds()) }, { "length", ai::daw::round2 (at.getLength().inSeconds()) } });
                    if (auto* a = dynamic_cast<te::AudioClipBase*> (c))
                    {
                        o.getDynamicObject()->setProperty ("gain_db", ai::daw::round2 (a->getGainDB()));
                        o.getDynamicObject()->setProperty ("fade_in_ms", ai::daw::round2 (a->getFadeIn().inSeconds() * 1000.0));
                        o.getDynamicObject()->setProperty ("fade_out_ms", ai::daw::round2 (a->getFadeOut().inSeconds() * 1000.0));
                        o.getDynamicObject()->setProperty ("muted", a->isMuted());
                    }
                    if (auto* m = dynamic_cast<te::MidiClip*> (c))
                    {
                        juce::StringArray notes;
                        for (auto* note : m->getSequence().getNotes()) notes.add (juce::String (note->getNoteNumber()));
                        o.getDynamicObject()->setProperty ("notes", notes.joinIntoString (" "));
                    }
                    clips->setProperty (juce::String (++n), o);
                }
                for (auto* b : tonkori::routing::buses (*edit))
                    if (auto* s = tonkori::routing::findSend (*t, tonkori::routing::busNumberOf (*b))) put (*sends, b->getName(), ai::object ({ { "level_db", ai::daw::round2 (s->getGainDb()) } }));
                auto* vol = t->getVolumePlugin();
                put (*tracks, t->getName(), ai::object ({ { "fader_db", vol != nullptr ? ai::daw::round2 (vol->getVolumeDb()) : 0.0 }, { "pan", vol != nullptr ? ai::daw::round2 (vol->getPan()) : 0.0 },
                                                          { "muted", t->isMuted (false) }, { "soloed", t->isSolo (false) }, { "frozen", tonkori::power::isFrozen (*t) },
                                                          { "inserts", insertsOf (t->pluginList) }, { "sends", juce::var (sends.get()) }, { "clips", juce::var (clips.get()) } }));
            }
            for (auto* m : edit->getMarkerManager().getMarkers()) put (*markers, m->getName(), ai::object ({ { "time", ai::daw::round2 (m->getPosition().getStart().inSeconds()) } }));
            auto& tr = edit->getTransport();
            const auto loop = tr.getLoopRange();
            return ai::object ({ { "tempo", ai::daw::round2 (edit->tempoSequence.getTempo (0)->getBpm()) },
                                 { "loop", ai::object ({ { "on", tr.looping.get() }, { "start", ai::daw::round2 (loop.getStart().inSeconds()) }, { "end", ai::daw::round2 (loop.getEnd().inSeconds()) } }) },
                                 { "tracks", juce::var (tracks.get()) }, { "markers", juce::var (markers.get()) }, { "master", ai::object ({ { "inserts", insertsOf (edit->getMasterPluginList()) } }) } });
        }

        te::Edit* session() const { return edit.get(); }

    private:
        te::Engine& engine;
        juce::File folder;
        juce::var sessions;
        std::unique_ptr<te::Edit> edit;
        int made = 0;

        std::shared_ptr<std::atomic<bool>> closed = std::make_shared<std::atomic<bool>> (false);
        bool planning = false;                                       // message thread only

        /** Closed is only ever set on the message thread, so what is waiting there either ran before it or does not run at all:
            whoever stopped waiting leaves nothing behind that could still be used. */
        void onMessageThread (std::function<void()> f) const
        {
            if (juce::MessageManager::existsAndIsCurrentThread()) { if (! *closed) f(); return; }
            struct Call { std::function<void()> f; juce::WaitableEvent done; };
            auto call = std::make_shared<Call>();
            call->f = std::move (f);
            juce::MessageManager::callAsync ([call, c = closed] { if (! *c) call->f(); call->done.signal(); });
            while (! call->done.wait (100)) if (*closed) return;
        }

        int numberOf (const juce::String& name) const
        {
            const auto all = te::getAudioTracks (*edit);
            for (int i = 0; i < all.size(); ++i) if (all[i]->getName() == name) return i + 1;
            return 0;
        }

        /** A quiet tone, long enough for every clip: the exam never needs to be heard, but a clip needs a file. */
        juce::File tone()
        {
            const auto f = folder.getChildFile ("tone.wav");
            if (f.existsAsFile()) return f;
            constexpr double rate = 8000.0;
            juce::AudioBuffer<float> b (1, (int) (rate * 120.0));
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.05f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * i / rate));
            juce::WavAudioFormat wav;
            if (auto out = f.createOutputStream())
                if (std::unique_ptr<juce::AudioFormatWriter> w { wav.createWriterFor (out.get(), rate, 1, 16, {}, 0) }) { out.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
            return f;
        }

        bool addClip (te::AudioTrack& t, const juce::var& c)
        {
            const auto start = te::TimePosition::fromSeconds ((double) c["start"]);
            const te::TimeRange range (start, te::TimeDuration::fromSeconds ((double) c["length"]));
            if (auto* notes = c["notes"].getArray())
            {
                auto m = t.insertMIDIClip (c["name"].toString(), range, nullptr);
                if (m == nullptr) return false;
                double beat = 0;
                for (auto& n : *notes) { m->getSequence().addNote ((int) n, te::BeatPosition::fromBeats (beat), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr); beat += 1.0; }
                return true;
            }
            return t.insertWaveClip (c["name"].toString(), tone(), { range, {} }, false) != nullptr;
        }
        JUCE_DECLARE_NON_COPYABLE (ExamDesk)
    };
}
