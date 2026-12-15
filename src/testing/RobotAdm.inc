// Included by Robot.inc inside the File menu script, after Export MIDI File (the session holds audio clips by then).
// Tonkori Immersive phase 7 (lane C): ADM BW64 export refused with no scene, then a track made an object, exported,
// and imported back.
{
    namespace adm = tonkori::immersive::adm;
    namespace im = tonkori::immersive;
    auto objectsBefore = std::make_shared<int> (0);
    S ("File > Export > Export ADM BW64...: with no Tonkori Immersive beds or objects it writes nothing and says so",
       [this] { out.getChildFile ("FM ADM.wav").deleteFile(); answer (out.getChildFile ("FM ADM")); invoke (Cmd::exportAdm); },
       [this] { return out.getChildFile ("FM ADM.wav").existsAsFile() ? juce::String ("a file was written for an empty scene") : juce::String(); }, 1500);
    S ("File > Export > Export ADM BW64...: a track made an object is written with its audio and position", [this]
       {
           for (auto* t : tracks())
               if (auto* at = dynamic_cast<te::AudioTrack*> (t))
                   for (auto* c : at->getClips())
                       if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr)
                       {
                           im::ObjectMeta m;
                           m.position.x = -0.5; m.position.y = 0.5; m.position.z = 0.25;
                           im::scene::addObject (*edit(), at->itemID, m, &edit()->getUndoManager());
                           answer (out.getChildFile ("FM ADM"));
                           invoke (Cmd::exportAdm);
                           return;
                       }
       },
       [this]
       {
           adm::Document d; adm::Report r;
           if (! adm::readFile (out.getChildFile ("FM ADM.wav"), d, nullptr, r)) return "FM ADM.wav missing or unreadable: " + r.error;
           return d.objects.size() == 1 && std::abs (d.objects[0].blocks[0].meta.position.x + 0.5) < 1e-12 ? juce::String() : juce::String ("the object is not in the file");
       }, 3000);
    S ("File > Import > Import ADM BW64...: the file comes back as a track that is an object in the scene", [this, objectsBefore]
       {
           *objectsBefore = im::scene::objects (*edit()).size();
           tracksBefore = tracks().size();
           answer (out.getChildFile ("FM ADM.wav"));
           invoke (Cmd::importAdm);
       },
       [this, objectsBefore]
       {
           return tracks().size() > tracksBefore && im::scene::objects (*edit()).size() == *objectsBefore + 1 ? juce::String() : juce::String ("no object track imported");
       }, 3000);
}
