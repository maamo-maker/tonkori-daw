// Included by Robot.inc inside the File menu script, after Export MIDI File (the session holds MIDI clips by then).
// Build 52, MusicXML (lane C): export plain and compressed, then import the compressed score back.
{
    namespace mx = tonkori::musicxml;
    auto midiBefore = std::make_shared<int> (0);
    auto notesOut = std::make_shared<int> (0);
    S ("File > Export > Export MusicXML...: the MIDI clips as a score (.musicxml)", [this] { answer (out.getChildFile ("FM score")); invoke (Cmd::exportMusicXml); },
       [this, notesOut]
       {
           mx::Score s; mx::Report r;
           if (! mx::readFile (out.getChildFile ("FM score.musicxml"), s, r)) return "FM score.musicxml missing or unreadable: " + r.error;
           *notesOut = s.numNotes();
           return s.numNotes() > 0 ? juce::String() : juce::String ("the score has no notes");
       }, 2000);
    S ("File > Export > Export MusicXML...: compressed (.mxl)", [this] { answer (out.getChildFile ("FM score.mxl")); invoke (Cmd::exportMusicXml); },
       [this, notesOut]
       {
           const auto f = out.getChildFile ("FM score.mxl");
           juce::ZipFile zip (f);
           if (zip.getEntry ("META-INF/container.xml") == nullptr) return juce::String ("FM score.mxl missing or not a MusicXML archive");
           mx::Score s; mx::Report r;
           return mx::readFile (f, s, r) && s.numNotes() == *notesOut ? juce::String() : "the .mxl reads back " + juce::String (s.numNotes()) + " notes, not " + juce::String (*notesOut);
       }, 2000);
    S ("File > Import > Import MusicXML...: the compressed score comes back as MIDI tracks", [this, midiBefore]
       {
           *midiBefore = countMidiClips();
           tracksBefore = tracks().size();
           answer (out.getChildFile ("FM score.mxl"));
           invoke (Cmd::importMusicXml);
       },
       [this, midiBefore] { return countMidiClips() > *midiBefore && tracks().size() > tracksBefore ? juce::String() : juce::String ("no MIDI track imported"); }, 2000);
}
