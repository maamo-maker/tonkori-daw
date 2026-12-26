// Included by Robot.inc in the MIDI robot's script, after Track > Tonkori Immersive > Remove. Build 55, main line:
// Make Ambisonic Bed on a 9-channel track, File > Import > Import B-format (a first-order FuMa .amb), and Export
// B-format: the scene as third-order ambiX and the imported track as FuMa, each read back. The tracks are removed after.
{
    namespace ie = tonkori::immersive::engine;
    namespace bf = tonkori::immersive::bformat;
    namespace ambi = tonkori::immersive::ambi;
    auto noiseOf = [] (int channels, int samples, int seed)
    {
        juce::AudioBuffer<float> b (channels, samples);
        juce::Random r (seed);
        for (int c = 0; c < channels; ++c) for (int i = 0; i < samples; ++i) b.setSample (c, i, (r.nextFloat() * 2.0f - 1.0f) * 0.05f);
        return b;
    };
    S ("Track > Tonkori Immersive > Make Ambisonic Bed on a 9-channel track: second order, playing to the speaker bus", [this, noiseOf]
       {
           imTracksBefore = tracks().size();
           const auto f = out.getChildFile ("Robot second order.wav");
           juce::String err;
           bf::writeAmbiX (f, noiseOf (9, 96000, 55), 48000.0, 32, err);
           edit()->ensureNumberOfAudioTracks (imTracksBefore + 1);
           auto* t = tracks()[imTracksBefore];
           t->insertWaveClip ("second order", f, { { {}, te::TimePosition::fromSeconds (2.0) }, {} }, false);
           mc.selectionManager.selectOnly (t);
           invoke (Cmd::immMakeAmbi);
       },
       [this]
       {
           auto* t = tracks()[imTracksBefore];
           auto* bed = t != nullptr ? ie::rendererOn<ie::AmbisonicBedPlugin> (*t) : nullptr;
           if (bed == nullptr) return juce::String ("no Ambisonic Bed plug-in");
           if (bed->order.get() != 2) return "order " + juce::String (bed->order.get());
           return t->getOutput().getDestinationTrack() == ie::speakerBus (*edit()) ? juce::String() : juce::String ("it does not play to the speaker bus");
       }, 1200);
    S ("File > Import > Import B-format...: a first-order FuMa .amb arrives as a track that is an ambisonic bed of order 1", [this, noiseOf]
       {
           const auto f = out.getChildFile ("Robot first order.amb");
           juce::String err;
           bf::writeFuMa (f, noiseOf (4, 48000, 56), 48000.0, err);
           tracksBefore = tracks().size();
           answer (f);
           invoke (Cmd::importBFormat);
       },
       [this]
       {
           if (tracks().size() <= tracksBefore) return juce::String ("no track imported");
           for (auto* t : tracks())
               if (auto* bed = ie::rendererOn<ie::AmbisonicBedPlugin> (*t); bed != nullptr && t->getName() == "Robot first order")
                   return bed->order.get() == 1 ? juce::String() : "order " + juce::String (bed->order.get());
           return juce::String ("the imported track is not an ambisonic bed");
       }, 2500);
    S ("File > Export > Export B-format: the scene as third-order ambiX, the imported track as FuMa; both read back", [this]
       {
           mc.exportBFormatTo (out.getChildFile ("Robot scene ambiX.wav"), true, 3, false);
           for (auto* t : tracks())
               if (t->getName() == "Robot first order") mc.selectionManager.selectOnly (t);
           mc.exportBFormatTo (out.getChildFile ("Robot track.amb"), false, 1, true);
       },
       [this]
       {
           juce::String why;
           bf::File a, b;
           juce::String ea, eb;
           if (! bf::read (out.getChildFile ("Robot scene ambiX.wav"), a, ea)) why << "the scene file: " << ea << "; ";
           else if (a.source != "ambiX" || a.order != 3 || a.audio.getNumChannels() != 16) why << "the scene file is " << a.source << " order " << a.order << "; ";
           if (! bf::read (out.getChildFile ("Robot track.amb"), b, eb)) why << "the track file: " << eb << "; ";
           else if (b.source != "FuMa" || b.order != 1) why << "the track file is " << b.source << " order " << b.order << "; ";
           while (tracks().size() > imTracksBefore) edit()->deleteTrack (tracks().getLast());
           return why;
       }, 4000);
}
