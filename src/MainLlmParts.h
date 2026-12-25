#pragma once

// Two parts of MainComponent that Tonkori LLM needs (MainLlm.inc). Included at the top of MainComponent.cpp, because its
// destructor has to know them whole.

#include "MainComponent.h"
#include "llm/LlmLocal.h"
#include "ui/LlmCheckPanel.h"
#include "ui/LlmExamPanel.h"
#include "ui/LlmWindow.h"
#include "ui/LicencesPanel.h"

/** What the service asks about the session, from its own threads: read here on the message thread, ten times a second. */
struct MainComponent::LlmSession : private juce::Timer
{
    struct Now
    {
        std::atomic<bool> recording { false }, rolling { false };
        juce::CriticalSection lock;
        juce::File audio;
    };
    std::shared_ptr<Now> now = std::make_shared<Now>();
    MainComponent& mc;

    explicit LlmSession (MainComponent& m) : mc (m) { startTimerHz (10); timerCallback(); }
    ~LlmSession() override { stopTimer(); }

    void timerCallback() override
    {
        auto* e = mc.edit.get();
        now->recording = e != nullptr && e->getTransport().isRecording();
        now->rolling = e != nullptr && (e->getTransport().isPlaying() || e->getTransport().isRecording());
        const auto file = e != nullptr ? tonkori::session::editFile (*e) : juce::File();
        const juce::ScopedLock sl (now->lock);
        now->audio = file == juce::File() ? juce::File() : file.getParentDirectory();
    }
};

/** Tonkori LLM kept answering, one question after another, while the benchmark plays. */
struct MainComponent::LlmTalker
{
    struct Shared { std::atomic<bool> stop { false }; std::atomic<int> pieces { 0 }; juce::CriticalSection lock; juce::String problem, who; };
    std::shared_ptr<Shared> shared = std::make_shared<Shared>();

    explicit LlmTalker (std::shared_ptr<tonkori::llm::Service> service)
    {
        std::thread ([s = shared, service]
        {
            tonkori::llm::Local::Host h;
            h.cancelled = [s] { return s->stop.load(); };
            h.sayPartial = [s] (const juce::String& who, const juce::String&, bool) { ++s->pieces; const juce::ScopedLock sl (s->lock); s->who = who; };
            tonkori::llm::Local talk (service, {}, h);
            while (! s->stop)
            {
                talk.clear();
                const auto o = talk.ask ("Explain, at length, how the sections of an orchestra are balanced against each other.");
                if (s->stop) return;
                if (o.problem.isNotEmpty() && ! o.answered) { const juce::ScopedLock sl (s->lock); s->problem = o.problem; return; }
            }
        }).detach();
    }
    ~LlmTalker() { shared->stop = true; }
};
