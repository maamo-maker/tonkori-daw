#include "SyncController.h"

namespace tonkori::sync
{
/** The chase's view of the session's transport. Positions are what is heard (the engine's audible
    time, which accounts for the output latency), so the error compares what comes out of the
    speakers with where the timecode is. */
struct SyncController::EditTransport : Chase::Transport
{
    EditTransport (te::Edit& e, SyncController& o) : edit (e), owner (o) {}
    te::Edit& edit;
    SyncController& owner;

    /** The engine's audible time changes once per audio block; between blocks it is extended by
        the time since the last callback (the engine's runs just before the controller's). */
    double position() override
    {
        auto& t = edit.getTransport();
        if (auto* ctx = t.getCurrentPlaybackContext())
        {
            double p = ctx->getAudibleTimelineTime().inSeconds();
            return t.isPlaying() ? p + owner.sinceLastBlock() : p;
        }
        return t.getPosition().inSeconds();
    }
    bool isPlaying() override { return edit.getTransport().isPlaying(); }
    void play() override { edit.getTransport().play (false); }
    void stop() override { edit.getTransport().stop (false, false); }
    void locate (double s) override { edit.getTransport().setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, s))); }
};

SyncController::SyncController (te::Engine& e, juce::PropertiesFile& p) : engine (e), props (p)
{
    te::MidiOutputDevice::timecodeSource().store (&mtcSource, std::memory_order_release);

    mtc.onReading = [this] (const MtcReader::Reading& r)
    {
        status.haveIncoming = true;
        status.incoming = r.tcSeconds;
        status.incomingRate = r.rateIndex;
        status.rateMismatch = r.type != mtcFormatFor (SessionClock::get().rateIndex.load()).type;
        if (settings.chase == Source::mtc)
        {
            chase.settings.frameSeconds = 1.0 / tc::rate (r.rateIndex).fps();
            chase.reading (r.tcSeconds, r.at, r.running);
        }
    };

    ltcDecoder.onFrame = [this] (const ltc::Timecode& t, int sampleIndex, bool reverse)
    {
        if (reverse) return;
        auto r = ltcRateFor (SessionClock::get().rateIndex.load (std::memory_order_relaxed));
        const bool mismatch = t.drop != ltc::isDrop (r) || t.frames >= ltc::nominalFps (r);
        ltcMismatch.store (mismatch, std::memory_order_relaxed);
        if (t.drop && ! ltc::isDrop (r)) r = ltc::Rate::fps2997df;
        // the frame just read has ended: the timecode is at the start of the next one
        const double tcSeconds = (double) (ltc::toFrameCount (t, r) + 1) / ltc::framesPerSecond (r);
        const double at = blockStartAt + sampleIndex / blockRate;
        const auto w = ltcFifo.write (1);
        if (w.blockSize1 > 0) ltcBuffer[(size_t) w.startIndex1] = { tcSeconds, at };
    };
    ltcDecoder.prepare (deviceRate);

    load();
    apply();
    engine.getDeviceManager().deviceManager.addAudioCallback (this);
    startTimer (10);
}

SyncController::~SyncController()
{
    stopTimer();
    engine.getDeviceManager().deviceManager.removeAudioCallback (this);
    if (midiInput != nullptr) midiInput->stop();
    midiInput.reset();
    te::MidiOutputDevice::timecodeSource().store (nullptr, std::memory_order_release);
}

void SyncController::setEdit (te::Edit* e)
{
    if (e == edit) return;
    edit = e;
    transport = e != nullptr ? std::make_unique<EditTransport> (*e, *this) : nullptr;
    chase.reset();
    sessionTimecodeChanged();
    if (edit != nullptr)
    {
        lastPlaying = edit->getTransport().isPlaying();
        lastRecording = edit->getTransport().isRecording();
        lastPos = edit->getTransport().getPosition().inSeconds();
    }
}

void SyncController::sessionTimecodeChanged()
{
    auto& clock = SessionClock::get();
    if (edit != nullptr)
    {
        clock.rateIndex.store (tc::rateIndex (*edit, &props));
        clock.startSeconds.store (tc::startSeconds (*edit));
    }
    chase.settings.startSeconds = clock.startSeconds.load();
    mtc.sessionRateIndex = clock.rateIndex.load();
}

//==============================================================================
void SyncController::load()
{
    settings.chase = (Source) juce::jlimit (0, 2, props.getIntValue ("tkSyncChase", 0));
    settings.midiIn = props.getValue ("tkSyncMidiIn");
    settings.ltcChannel = juce::jmax (0, props.getIntValue ("tkSyncLtcChannel", 0));
    settings.offsetSeconds = props.getDoubleValue ("tkSyncOffset", 0.0);
    settings.relockFrames = juce::jlimit (0.25, 1000.0, props.getDoubleValue ("tkSyncRelock", 1.0));
    settings.obeyMmc = props.getBoolValue ("tkSyncObeyMmc", true);
    settings.mtcOut = props.getValue ("tkSyncMtcOut");
    settings.mmcOut = props.getValue ("tkSyncMmcOut");
    settings.mmcDeviceId = juce::jlimit (0, 127, props.getIntValue ("tkSyncMmcId", mmc::allCall));
}

void SyncController::save() const
{
    props.setValue ("tkSyncChase", (int) settings.chase);
    props.setValue ("tkSyncMidiIn", settings.midiIn);
    props.setValue ("tkSyncLtcChannel", settings.ltcChannel);
    props.setValue ("tkSyncOffset", settings.offsetSeconds);
    props.setValue ("tkSyncRelock", settings.relockFrames);
    props.setValue ("tkSyncObeyMmc", settings.obeyMmc);
    props.setValue ("tkSyncMtcOut", settings.mtcOut);
    props.setValue ("tkSyncMmcOut", settings.mmcOut);
    props.setValue ("tkSyncMmcId", settings.mmcDeviceId);
}

void SyncController::setSettings (const Settings& s)
{
    const bool sourceChanged = s.chase != settings.chase;
    settings = s;
    save();
    if (sourceChanged) { chase.reset(); mtc.reset(); status = {}; }
    apply();
}

void SyncController::apply()
{
    // MIDI input: MTC and MMC
    const bool wantIn = settings.midiIn.isNotEmpty();
    if (midiInput != nullptr && (! wantIn || midiInput->getIdentifier() != settings.midiIn))
    {
        midiInput->stop();
        midiInput.reset();
    }
    if (wantIn && midiInput == nullptr)
        if ((midiInput = juce::MidiInput::openDevice (settings.midiIn, this)) != nullptr)
            midiInput->start();

    ltcChannel.store (settings.ltcChannel);
    ltcOn.store (settings.chase == Source::ltc);
    chase.settings.offsetSeconds = settings.offsetSeconds;
    chase.settings.relockFrames = settings.relockFrames;
    if (settings.chase == Source::ltc)
        chase.settings.frameSeconds = 1.0 / ltc::framesPerSecond (ltcRateFor (SessionClock::get().rateIndex.load()));

    // MIDI outputs: MTC from the one chosen (through the engine, patch 0007); MMC is sent directly
    auto& dm = engine.getDeviceManager();
    for (int i = dm.getNumMidiOutDevices(); --i >= 0;)
        if (auto* mo = dm.getMidiOutDevice (i))
        {
            const bool mtcHere = settings.mtcOut.isNotEmpty() && mo->getName() == settings.mtcOut;
            const bool mmcHere = settings.mmcOut.isNotEmpty() && mo->getName() == settings.mmcOut;
            if ((mtcHere || mmcHere) && ! mo->isEnabled()) mo->setEnabled (true);
            if (mo->isSendingTimecode() != mtcHere) mo->flipSendingTimecode();
        }
    status.chasing = settings.chase != Source::off;
}

te::MidiOutputDevice* SyncController::outputNamed (const juce::String& name) const
{
    if (name.isEmpty()) return nullptr;
    auto& dm = engine.getDeviceManager();
    for (int i = dm.getNumMidiOutDevices(); --i >= 0;)
        if (auto* mo = dm.getMidiOutDevice (i))
            if (mo->getName() == name && mo->isEnabled()) return mo;
    return nullptr;
}

//==============================================================================
void SyncController::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    handleMidi (m, m.getTimeStamp() > 0 ? m.getTimeStamp() : now());
}

void SyncController::handleMidi (const juce::MidiMessage& m, double at)
{
    if (! m.isQuarterFrame() && ! m.isSysEx()) return;
    const juce::ScopedLock sl (midiLock);
    if (midiQueue.size() < 4096) midiQueue.push_back ({ m, at });
}

void SyncController::handleLtc (const float* samples, int n, double sampleRate, double firstSampleAt)
{
    if (std::abs (sampleRate - blockRate) > 0.5)
    {
        blockRate = sampleRate;
        ltcDecoder.prepare (sampleRate);
    }
    blockStartAt = firstSampleAt;
    ltcDecoder.process (samples, n);
}

void SyncController::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    deviceRate = d->getCurrentSampleRate();
    card.aboutToStart();
    inputLatency = d->getInputLatencyInSamples() / juce::jmax (1.0, deviceRate);
    blockRate = deviceRate;
    ltcDecoder.prepare (deviceRate);
}

void SyncController::audioDeviceIOCallbackWithContext (const float* const* ins, int numIns, float* const* outs, int numOuts,
                                                       int n, const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < numOuts; ++c) if (outs[c] != nullptr) juce::FloatVectorOperations::clear (outs[c], n);
    const double wall = now();
    lastCallbackAt.store (wall, std::memory_order_relaxed);
    const double ended = card.block (wall, n / juce::jmax (1.0, deviceRate));
    if (! ltcOn.load (std::memory_order_relaxed)) return;
    const int ch = ltcChannel.load (std::memory_order_relaxed);
    if (ch < 0 || ch >= numIns || ins[ch] == nullptr) return;
    // this block was captured over the last n samples, plus the input latency (by the card's time: see CardClock)
    handleLtc (ins[ch], n, deviceRate, ended - n / deviceRate - inputLatency);
}

//==============================================================================
double SyncController::sinceLastBlock() const
{
    // chasing LTC, both are read as of the card's last block (see tick)
    if (settings.chase == Source::ltc) return 0.0;
    const double since = now() - lastCallbackAt.load (std::memory_order_relaxed);
    return since >= 0.0 && since < longestQuiet ? since : 0.0;
}

void SyncController::tick (double t)
{
    // the session's timecode can change at any time (Inspector, Session Info, an AAF import)
    if (edit != nullptr)
    {
        auto& clock = SessionClock::get();
        if (tc::rateIndex (*edit, &props) != clock.rateIndex.load() || tc::startSeconds (*edit) != clock.startSeconds.load())
        {
            sessionTimecodeChanged();
            if (settings.chase == Source::ltc) apply();
        }
    }

    std::vector<MidiItem> items;
    {
        const juce::ScopedLock sl (midiLock);
        items.swap (midiQueue);
    }
    for (auto& it : items)
    {
        if (it.m.isQuarterFrame() || MtcReader::isFullFrame (it.m)) mtc.handle (it.m, it.at);
        else obeyMmc (it.m);
    }

    const auto r = ltcFifo.read (ltcFifo.getNumReady());
    auto take = [this] (int start, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            const auto& x = ltcBuffer[(size_t) (start + i)];
            status.haveIncoming = true;
            status.incoming = x.tc;
            status.incomingRate = SessionClock::get().rateIndex.load();
            if (settings.chase == Source::ltc) chase.reading (x.tc, x.at, true);
        }
    };
    take (r.startIndex1, r.blockSize1);
    take (r.startIndex2, r.blockSize2);
    if (settings.chase == Source::ltc) status.rateMismatch = ltcMismatch.load();

    if (settings.chase != Source::off && transport != nullptr)
    {
        // LTC and the transport both step with the card's blocks, so they are compared as of the end of its last one, by its
        // own time. That is also where a jump lands: a command takes effect with the next block, which begins there, however
        // long the audio thread is in coming to run it. (Aimed at where the timecode was by the wall clock, a jump landed
        // as far off as the thread was late, and was made again, and again.) MTC comes by the wall clock
        bool judge = true;
        double at = t;
        if (settings.chase == Source::ltc)
        {
            const double quiet = t - lastCallbackAt.load (std::memory_order_relaxed);
            const bool stopped = quiet > chase.settings.freewheelSeconds;      // then time goes on without it, and the chase stops
            judge = stopped || quiet < longestQuiet;                            // a card that is only slow in coming: nothing has moved, neither the timecode nor the transport
            at = stopped ? card.at (t) : card.end();
        }
        if (judge) chase.update (*transport, at);
        status.state = chase.state;
        status.incomingRunning = chase.incomingRunning;
        status.errorMs = chase.error * 1000.0;
        status.relocks = chase.relocks;
        status.fineTrims = chase.fineTrims;
        status.fineCheck = chase.fineCheck;
    }
    sendMmcEdges();
}

//==============================================================================
void SyncController::obeyMmc (const juce::MidiMessage& m)
{
    if (! settings.obeyMmc || edit == nullptr) return;
    const auto x = mmc::parse (m, SessionClock::get().rateIndex.load());
    if (! x.ok || (x.deviceId != mmc::allCall && x.deviceId != settings.mmcDeviceId)) return;

    auto& t = edit->getTransport();
    switch (x.command)
    {
        case mmc::play: case mmc::deferredPlay: t.play (false); status.lastMmc = "Play"; break;
        case mmc::stop: case mmc::pause:        t.stop (false, false); status.lastMmc = "Stop"; break;
        case mmc::recordStrobe:                 t.record (false); status.lastMmc = "Record"; break;
        case mmc::recordExit:                   if (t.isRecording()) t.stop (false, false); status.lastMmc = "Record exit"; break;
        case mmc::locate:
            t.setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, x.tcSeconds - SessionClock::get().startSeconds.load() + settings.offsetSeconds)));
            status.lastMmc = "Locate";
            break;
        default: return;
    }
    suppressMmc = true;          // don't send the change back
}

void SyncController::sendMmc (const juce::MidiMessage& m)
{
    if (auto* mo = outputNamed (settings.mmcOut)) mo->fireMessage (m);
}

void SyncController::sendMmcEdges()
{
    if (edit == nullptr) return;
    auto& t = edit->getTransport();
    const bool playing = t.isPlaying(), recording = t.isRecording();
    const double pos = t.getPosition().inSeconds();
    const bool quiet = suppressMmc || settings.chase != Source::off || settings.mmcOut.isEmpty();
    suppressMmc = false;

    if (! quiet)
    {
        const int id = settings.mmcDeviceId;
        if (playing != lastPlaying) sendMmc (mmc::command (id, playing ? (recording ? mmc::recordStrobe : mmc::play) : mmc::stop));
        else if (playing && recording != lastRecording) sendMmc (mmc::command (id, recording ? mmc::recordStrobe : mmc::recordExit));
        if (! playing && std::abs (pos - lastPos) > 1.0e-3)
            sendMmc (mmc::locateTo (id, mtcFormatFor (SessionClock::get().rateIndex.load()), pos + SessionClock::get().startSeconds.load()));
    }
    lastPlaying = playing;
    lastRecording = recording;
    lastPos = pos;
}
}
