// Lane D, Build 55: the File menu robot's Tonkori Immersive stems steps. Included inside the Robot class by Robot.inc.
//
// - File > Export > Tonkori Immersive Stems... in a session with no speaker bus: a message says how to make one, and
//   nothing is written.
// - Track 1 made an object (its tone through the speaker bus); the command again with 5.1.4 and 7.1.4 ticked: the
//   dialog's Export..., the file dialog's name, two files: each read back has its speakers named in channel order in
//   its iXML track list, and the session's own output layout is as it was. The object is undone afterwards.

    juce::File immersiveStemsFolder() { return out.getChildFile ("immersive stems"); }

    void buildImmersiveStemsSteps()
    {
        namespace st = tonkori::immersive::stems;
        namespace ie = tonkori::immersive::engine;

        S ("File > Export > Tonkori Immersive Stems with no speaker bus: a message, no file", [this]
           {
               immersiveStemsFolder().deleteRecursively();
               immersiveStemsFolder().createDirectory();
               invoke (Cmd::exportImmersiveStems);
           },
           [this]
           {
               if (edit() && ie::speakerBus (*edit()) != nullptr) return juce::String ("this session already has a speaker bus");
               return immersiveStemsFolder().getNumberOfChildFiles (juce::File::findFiles) == 0 ? juce::String() : juce::String ("a file was written");
           }, 800);

        S ("Tonkori Immersive Stems: track 1 an object, 5.1.4 and 7.1.4 ticked: two files, each naming its speakers in channel order", [this]
           {
               if (! edit() || tracks().isEmpty()) return;
               ie::registerTypes (mc.engine);
               edit()->getUndoManager().beginNewTransaction ("Robot: make an object");
               tonkori::immersive::ObjectMeta meta;
               meta.position.cartesian = true;
               ie::makeObject (*edit(), *tracks()[0], meta, &edit()->getUndoManager());
               mc.props().setValue ("tkImmersiveStems", "5.1.4,7.1.4");
               mc.props().setValue ("tkImmersiveStemsBits", 24);
               answer (immersiveStemsFolder().getChildFile ("Robot stems.wav"));
               invoke (Cmd::exportImmersiveStems);
           },
           [this]
           {
               juce::StringArray problems;
               for (auto id : { "5.1.4", "7.1.4" })
               {
                   const auto f = immersiveStemsFolder().getChildFile (juce::String ("Robot stems ") + id + ".wav");
                   if (! f.existsAsFile()) { problems.add (f.getFileName() + " missing"); continue; }
                   const auto rb = st::read (f);
                   const auto& l = *st::layout (id);
                   if (! rb.ok || rb.channels != l.channels() || (int) rb.tracks.size() != l.channels()) { problems.add (f.getFileName() + ": " + juce::String (rb.channels) + " channels, " + juce::String ((int) rb.tracks.size()) + " named"); continue; }
                   for (int k = 0; k < l.channels(); ++k)
                       if (rb.tracks[(size_t) k].name != st::speakerName (l.speakers[(size_t) k]) || rb.tracks[(size_t) k].channelIndex != k + 1)
                       { problems.add (f.getFileName() + ": channel " + juce::String (k + 1) + " is " + rb.tracks[(size_t) k].name); break; }
                   if (! rb.description.contains (id)) problems.add (f.getFileName() + ": the BWF description lacks the layout");
               }
               if (edit() != nullptr && tonkori::immersive::scene::outputLayout (*edit()).id != "7.1.4") problems.add ("the session's output layout changed");
               return problems.joinIntoString ("; ");
           }, 3000);

        S ("Tonkori Immersive Stems: the object undone", [this] { if (edit()) edit()->getUndoManager().undo(); }, [] { return juce::String(); }, 600);
    }
