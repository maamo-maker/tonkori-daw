// Session Tools: the example extension that comes with Tonkori DAW.
// Each function below is an action named in extension.json; docs/EXTENSIONS.md describes the whole interface.

// Tracks are numbered from 1 as in the mixer; tonkori.session() lists them.
function trackList () {
  return tonkori.session ().tracks;
}

// Number the Selected Tracks: "Bass" becomes "02 Bass". A number already there is replaced, so it can be run again.
function numberTracks (values) {
  const all = trackList ();
  let chosen = tonkori.selection ().tracks;
  if (chosen.length === 0) chosen = all.map (t => t.number);
  const start = Number (values.start || 1);
  const width = String (start + chosen.length - 1).length < 2 ? 2 : String (start + chosen.length - 1).length;
  chosen.forEach ((number, i) => {
    const track = all.find (t => t.number === number);
    if (track === undefined) return;
    const bare = track.name.replace (/^\d+\s+/, "");
    const label = String (start + i).padStart (width, "0");
    tonkori.tool ("set_track", { track: number, name: label + " " + bare });
  });
  tonkori.message ("Session Tools: " + chosen.length + (chosen.length === 1 ? " track" : " tracks") + " numbered");
}

// Add a Vocal Track Set: the names come from this extension's settings, so they can be changed once and kept.
function vocalSet () {
  const names = extension.settings.get ("vocalNames", ["Lead Vocal", "Double", "Harmony 1", "Harmony 2"]);
  const bus = tonkori.tool ("add_track", { name: "Vocal Bus", bus: true });
  names.forEach (name => {
    const added = tonkori.tool ("add_track", { name: name });
    tonkori.tool ("set_send", { track: added.track, bus: bus.name, level_db: -6 });
  });
  tonkori.message ("Session Tools: " + names.length + " vocal tracks and their bus");
}

// Bounce the Mix with Today's Date.
function bounceDated () {
  const now = new Date ();            // (the date here: toISOString gives the one in Greenwich, which is tomorrow's by the evening)
  const two = n => String (n).padStart (2, "0");
  const today = now.getFullYear () + "-" + two (now.getMonth () + 1) + "-" + two (now.getDate ());
  const answer = tonkori.ask ("Bounce the mix", [
    { name: "name", label: "File name", value: "Mix " + today },
    { name: "bits", label: "Word length", value: "24", choices: ["16", "24", "32"] }
  ]);
  if (answer === null) return;          // Cancel
  const done = tonkori.tool ("export_mix", { name: answer.name, bits: Number (answer.bits), format: "wav" });
  tonkori.log ("Bounced " + done.file + " (" + done.seconds + " s) into " + done.folder);
}

// Write a Session Report to the Console.
function sessionReport () {
  const s = tonkori.session ();
  tonkori.log ("Session: " + s.tracks.length + " tracks, " + s.length_seconds + " s at " + s.tempo_bpm + " BPM, " + s.sample_rate + " Hz");
  s.tracks.forEach (t => {
    const inserts = t.inserts.map (i => i.name).join (", ");
    tonkori.log ("  " + t.number + ". " + t.name + ": " + t.clips + (t.clips === 1 ? " clip" : " clips")
                 + ", fader " + t.fader_db + " dB" + (inserts.length > 0 ? ", " + inserts : ""));
  });
}

// Called whenever a session opens (with its name and file) and closes.
function onSessionOpened (session) {
  tonkori.log ("Session Tools: " + session.name + " is open");
}
