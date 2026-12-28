// Included by MainComponent.cpp. Clip > Split Channels (model/SplitChannels.h), and a movie's sound put on tracks (File >
// Import > Import Video).

#include "../tests/MovieMaker.h"             // the robot's own movie (src/testing/RobotMovieSound.inc)

void MainComponent::splitChannels (bool frontPairInStereo)
{
    namespace sc = tonkori::splitchannels;
    if (edit == nullptr) return;
    juce::Array<te::AudioClipBase*> clips;
    for (auto* c : clipsForCommand())
        if (auto* a = dynamic_cast<te::AudioClipBase*> (c)) clips.add (a);
    if (clips.isEmpty()) { statusBar.flashMessage ("Split Channels: select the audio clips to split"); return; }

    const auto how = frontPairInStereo ? sc::Split::frontPair : sc::Split::allMono;
    bool any = false;
    for (auto* c : clips) any = any || sc::partsOf (*c, how).size() > 1;
    if (! any)
    {
        // say why, and what would work
        const bool stereo = frontPairInStereo && std::any_of (clips.begin(), clips.end(), [] (te::AudioClipBase* c) { return sc::partsOf (*c, sc::Split::allMono).size() > 1; });
        statusBar.flashMessage (stereo ? "Nothing to split: left and right are all there is. Split Channels to Mono Tracks puts them on a track each"
                                       : "Nothing to split: " + juce::String (clips.size() == 1 ? "this clip plays" : "these clips play") + " one channel");
        return;
    }
    edit->getUndoManager().beginNewTransaction ("Split channels to tracks");
    te::Edit::UndoTransactionInhibitor oneStep (*edit);
    const auto res = sc::split (*edit, clips, how, [] (te::AudioTrack& t)
    {
        // a bed or an object plays to the speaker bus through its own renderer, which its split tracks do not have
        namespace ie = tonkori::immersive::engine;
        return ie::rendererOn<ie::BedPlugin> (t) != nullptr || ie::rendererOn<ie::ObjectPlugin> (t) != nullptr || ie::rendererOn<ie::AmbisonicBedPlugin> (t) != nullptr;
    });
    selectionManager.deselectAll();
    for (auto* c : res.made) selectionManager.addToSelection (c);
    statusBar.flashMessage (res.describe());
    if (view) view->changed();
    // the new tracks in sight, the last one too
    if (arrange != nullptr)
        for (auto* c : { res.made.getFirst(), res.made.getLast() })
            if (c != nullptr && c->getTrack() != nullptr) arrange->showTrack (*c->getTrack());
}

/** One stream of a movie's sound, already written to `file`: on one track, or its channels on tracks of their own.
    Returns what each track plays ("L R, C, LFE, Ls, Rs"). */
juce::String MainComponent::placeMovieSound (const juce::File& file, const juce::String& name, te::TimePosition start, int how)
{
    namespace sc = tonkori::splitchannels;
    te::AudioFile af (engine, file);
    const te::TimeRange range { start, start + te::TimeDuration::fromSeconds (af.getLength()) };
    auto newTrack = [this]
    {
        edit->ensureNumberOfAudioTracks (te::getAudioTracks (*edit).size() + 1);
        return te::getAudioTracks (*edit).getLast();
    };
    const auto parts = how == 0 ? std::vector<sc::Part>()
                                : tonkori::channelnames::parts (tonkori::channelnames::of (file, af.getNumChannels()), how == 1 ? sc::Split::frontPair : sc::Split::allMono);
    if (parts.size() < 2)
    {
        if (auto* t = newTrack())
        {
            t->setName (name);
            t->insertWaveClip (name, file, { range, {} }, false);
        }
        return {};
    }
    for (auto& p : parts)
        if (auto* t = newTrack())
        {
            t->setName (name + " " + p.name);
            if (auto c = t->insertWaveClip (t->getName(), file, { range, {} }, false)) sc::play (*c, p);
            sc::place (*t, p, 0.0f);
        }
    return tonkori::channelnames::describe (parts);
}
