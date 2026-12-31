# The Clip menu

The Clip menu holds everything that is done to a clip: its name, its fades and gain, its grouping, its processing, and what can be made from it, from stems to MIDI to a transcript. Most of these are also on a clip's right-click menu.

<figure class="wide" data-shot="win-menu-clip"><figcaption>The Clip menu.</figcaption></figure>

<div data-ref="keyset"></div>

No command here changes your audio files. Processing writes a new file and points the clip to it. The original stays, and can be brought back.

## Names and state

### {{Clip > Rename}}

Renames the first selected clip, or the first selected track if no clip is selected. The file's name on disk does not change.

### {{Clip > Batch Rename...}}

Renames all the selected clips at once, in timeline order. Leave a field empty to skip it.

<figure data-shot="ask-batch-rename"><figcaption>Batch Rename.</figcaption></figure>

| Field | What it does |
|---|---|
| Find, Replace with | Replaces text inside each name |
| Add before | Puts text in front of each name |
| Add after | Puts text at the end of each name |
| Numbering | No numbers; from 1 with two digits (01, 02); from 1 with three digits (001, 002) |
| Files | Rename the clips only; or rename their audio files too, when they are inside this session's folder |

If files are renamed, the session is saved at once so that it points to the new names. Files used outside the session's folder are skipped, and the status bar names them. One Undo puts back every name and every file.

### {{Clip > Deactivate Selection}}

Mutes the selected clips, or brings them back. A muted clip stays in place and is dimmed. With tracks selected and no clips, it mutes the tracks, and the tracks their mix groups link to them. Every selected track goes to the opposite of the first one's state. Mute-safe tracks are left alone.

### {{Clip > Mute / Unmute Clips}}

Silences the selected clips where they lie, or lets them sound again.

### {{Clip > Reverse Audio Clip}}

Plays the selected clips backwards, and forwards again. A reversed copy is made in the background; the clip plays as soon as it is ready.

### {{Clip > Remove Silence...}}

Cuts the selected clips at their silences.

<figure data-shot="ask-remove-silence"><figcaption>Remove Silence.</figcaption></figure>

| Field | Range | What it does |
|---|---|---|
| Preset | As last time, and the five below | Fills in the other fields |
| Silence is below (dB) | −90 to 0 | Anything quieter counts as silence |
| And lasts at least (ms) | 10 to 60,000 | Shorter pauses are left in |
| Keep before each sound (ms) | 0 to 5,000 | Room for a breath or a soft attack |
| Keep after each sound (ms) | 0 to 5,000 | Room for a tail |
| Fade at each cut (ms) | 0 to 500 | A fade in and out on every piece |
| Afterwards | Leave the gaps; Close the gaps | Close the gaps moves the pieces together |

| Preset | Below | At least | Before | After | Fade | Gaps |
|---|---|---|---|---|---|---|
| Vocals | −42 dB | 350 ms | 30 ms | 180 ms | 10 ms | Left |
| Dialogue | −45 dB | 500 ms | 60 ms | 250 ms | 15 ms | Left |
| Podcast | −40 dB | 800 ms | 80 ms | 300 ms | 20 ms | Closed |
| Instruments | −50 dB | 250 ms | 10 ms | 150 ms | 8 ms | Left |
| Sound effects | −55 dB | 150 ms | 5 ms | 80 ms | 3 ms | Left |

Stretched, looped and reversed clips are left alone; the status bar says how many. It also says how many seconds went and how many pieces were kept. If words are clipped at their ends, raise "Keep after each sound" before you lower the threshold.

## Groups and the library

### {{Clip > Group Clips}}

Ties two or more clips together, on one track or several. A group moves, splits, copies, trims and deletes as one. Use it for the clips of a drum kit, or for a sound effect made of layers.

### {{Clip > Ungroup Clips}}

Lets each clip move on its own again.

### {{Clip > Save Clip Group to Library...}}

Keeps the group, with the place of each clip, under a name. It goes into the session's library and into the shared library folder, so other sessions can insert it. Group the clips first.

### {{Clip > Insert from Library...}}

Opens a menu of the saved groups. The one you choose is placed at the insert marker, from the selected track down. The clips arrive grouped.

### {{Clip > Replace Clip with Clip List Selection}}

Puts another clip or file in the place of the selected clips. Choose it first in {{Window > Clip List...}}. Each clip keeps its position, length, fades and gain, and plays the new audio. Use it to try another take of a line everywhere it is used.

### {{Clip > Beat Detective...}}

Puts a performance on the grid without stretching it. Select the tracks to conform together, such as a kit's microphones.

<figure data-shot="dialog-beat-detective-7"><figcaption>Beat Detective.</figcaption></figure>

| Field | Choices | What it does |
|---|---|---|
| Conform to | Quarter, eighth or sixteenth notes; eighth or sixteenth triplets | The grid the beats go to |
| Strength | 100, 75, 50, 25% | How far each beat moves towards the grid. 50% halves the timing error and keeps the feel |
| Swing | None, 25, 50, 66% | Delays every other division. 66% is a triplet feel |
| Range | Time selection, Whole session | |

The tracks are analysed as one group: an attack on any of them is a beat for all. Each beat is cut just before its attack and moved by the same amount on every track, so the lag between close and far microphones is kept. The status bar says how many beats were found and how many pieces moved. One Undo restores the take.

To move the grid to the performance instead, see [Tempo and warp](#tempo).

## Processing

### {{Clip > Process with Plug-in...}}

<figure data-shot="ask-process-with-plug-in"><figcaption>The menu Process with Plug-in opens.</figcaption></figure>

Prints a plug-in into the selected clips.

1. Select the clips, choose the command, and pick any plug-in from the menu.
2. Its window opens, with a small panel beside it. Set the plug-in.
3. Click **Process**.

Each clip gets a new file and keeps its place, fades and gain. **Run it in a process of its own** is ticked when the plug-in allows it: a crash then stops only the processing.

The original stays in the Clip List. Use it to free the CPU from a heavy plug-in, or to put an effect on one word.

### {{Clip > Layers}}

[[Opt Cmd Y]]. What the clip is made of: drums, bass, vocals and so on, each on a lane under it with its own level, pan, mute and solo. The first time they are looked for, in the background. After that the same key shows and hides them. While they are looked for it stops the search. See [Layers under a clip](#notes).

### {{Clip > Layers to Tracks}}

Puts each layer of the clip on a track of its own under the clip's, in a group, as a clip with the same place, length, fades and stretch. The clip is muted. One Undo brings it all back. Regions of the Spectral Editor and moved notes stay with the clip: the tracks have the layers as they were found, with their silent and louder stretches.

### {{Clip > Remove Layers}}

Takes the clip's layers away: it plays its recording again. What was found stays beside the session, so finding them again takes a moment.

### {{Clip > Notes...}}

Opens the notes of the selected audio clip under the arrangement. See [Notes under the arrangement](#notes).

### {{Clip > Spectral Editor...}}

The clip's sound as a picture, time across and pitch upwards, to turn down or heal one part of it. See [Spectral editing](#spectral).

### {{Clip > Revert to Unprocessed}}

Makes the selected clips play what they played before their last process. Use it again to go back one process further.

### {{Clip > Play as MPE}}

For MIDI clips. Turned on, each note plays on its own channel, 2 to 16, with its own pitch bend, pressure and slide. Turned off, every note plays on the clip's channel. The expression is kept, and not sent.

### {{Clip > Overwrite on Drop}}

Ticked, a clip dropped onto another replaces what it lands on. Hold Command as you release to put it on a take lane instead. Unticked, both play where they overlap. The setting belongs to the session.

## Fades

How fades are drawn by hand is in [Clips, fades and gain](#clips).

<figure data-shot="win-menu-clip--fades"><figcaption>Clip › Fades.</figcaption></figure>

### {{Clip > Fades > Fade Editor...}}

Opens the editor for the fade nearest the cursor: the fade-in when the cursor is in the first half of the clip, the fade-out in the second. If the Inspector is showing, it goes to the fade fields there. Length and curve are numbers, so a fade can be repeated exactly.

### {{Clip > Fades > Create Fades / Crossfade from Selection}}

Makes fades from the time selection, as Pro Tools does.

| The selection covers | It makes |
|---|---|
| The join between two clips | An equal-power crossfade as long as the selection. Both clips are extended into it as far as their audio goes |
| A clip's start or end | A fade from the edge to the selection's other end |
| A range inside a clip | A fade in to its end, if it is in the first half; a fade out from its start, if in the second |

With no time selection, the selected clips get a 10 ms fade at each end that has none.

### {{Clip > Fades > Delete Fades}}

Removes both fades from the selected clips.

### {{Clip > Fades > Fades On/Off (selected clips)}}

Switches the fades off and keeps them. Switch them on again and they come back as they were. For checking whether a fade is hiding something.

### {{Clip > Fades > Session Auto-Fades On/Off}}

Puts a short fade on every clip edge that has none. Its length and shape are set in the Inspector's Session panel. It is off in a new session, so an untouched clip plays bit for bit.

### {{Clip > Crossfade Editor...}}

Opens the crossfade between two selected clips, or the one at the cursor.

| Control | What it does |
|---|---|
| Length | The length of the overlap, typed |
| Splice offset | Moves the splice point without moving either clip |
| Alignment | How much of the crossfade is after the splice point, in percent |
| Curve, for each side | The shape of the fade-out and of the fade-in |
| Link curves | Keeps the two curves matched |
| Sum: correlated / uncorrelated | What the drawn sum assumes. Correlated for two takes of the same phase, such as a join inside one recording; uncorrelated for different sounds |
| Audition | Plays from 2 seconds before to 1 second after |

Drag in the graph to move the splice point. Option-drag to change the length. Every change is heard at once.

## Clip gain

<figure data-shot="win-menu-clip--clip-gain"><figcaption>Clip › Clip Gain.</figcaption></figure>

### {{Clip > Clip Gain > Clip Gain +1 dB}}

Raises the selected clips by 1 dB, up to +24 dB. If a clip has a gain line, the whole line goes up.

### {{Clip > Clip Gain > Clip Gain -1 dB}}

Lowers them by 1 dB.

### {{Clip > Clip Gain > Show Clip Gain Lines}}

Shows the gain line over every clip, where points can be clicked in and dragged.

### {{Clip > Clip Gain > Clear Clip Gain Line}}

Removes the line's points from the selected clips. The clip's own gain stays.

## Time and pitch

<figure data-shot="win-menu-clip--time-pitch"><figcaption>Clip › Time & Pitch.</figcaption></figure>

### {{Clip > Time & Pitch > Time and Pitch, Offline...}}

Asks for a length in per cent and a shift in semitones and cents, and writes the result as a new file. The clip then plays that. A clip of any length takes the same memory. **Cancel** stops it at once: the clip is as it was, and nothing of the new file stays.

### {{Clip > Time & Pitch > Restore the Original Audio}}

The clip plays the file it had before.

### {{Clip > Time & Pitch > Reset Time & Pitch}}

Puts the selected clips back to their recorded length, speed and pitch. Option-drag a clip's edge to stretch it; type the percentage and the pitch in the Inspector.

## Tempo and warp

[Tempo and warp](#tempo) explains these.

### {{Clip > Tempo and Warp > Follow the Session Tempo}}

The clip stretches with the session's tempo, or stops doing so.

### {{Clip > Tempo and Warp > Warp Markers on the Attacks}}

Puts a warp marker on every attack it finds in the clip.

### {{Clip > Tempo and Warp > Quantise the Warp Markers to the Grid}}

Moves each marker to the nearest line of the grid, and the audio with it.

### {{Clip > Tempo and Warp > Quantise the Warp Markers Half Way}}

The same, but only half the distance: tighter, and still played by a person.

### {{Clip > Tempo and Warp > Clear Warp}}

Takes the markers away. The clip plays as it was recorded.

## Takes

<figure data-shot="win-menu-clip--takes"><figcaption>Clip › Takes.</figcaption></figure>

### {{Clip > Takes > Show/Hide Take Lanes}}

Shows or hides the take lanes of the selected tracks. With no track selected, those of every track that has takes.

### {{Clip > Takes > Promote Selection to Main Lane}}

Copies the selected take to the main lane, over the time selection, or over its whole length. The main lane gets a short crossfade at each end. This is comping from the keyboard. See [Recording](#recording).

## Split Channels

Puts the channels of a clip on tracks of their own, under the clip's track. Nothing is copied or rendered: each new clip plays its channels of the same file, with the clip's place, fades, gain, speed and pitch. The clip itself stays where it is, muted. One Undo takes it all back.

The new tracks are named by their channels and play to the same output, at the same level, each panned to its side. Plug-ins and sends stay on the clip's own track.

### {{Clip > Split Channels > Split Channels to Tracks, Front Pair in Stereo}}

Left and right stay together on one stereo track. Every other channel gets a mono track: C, LFE, Ls and Rs for a 5.1 clip.

### {{Clip > Split Channels > Split Channels to Mono Tracks}}

Every channel gets a mono track. This one splits a stereo clip into left and right.

## Field Recorder

For picture sound: the editor cut with a two-track guide, and the location recorder has every microphone. These commands find the full recordings and put them under the guide.

<figure data-shot="win-menu-clip--field-recorder"><figcaption>Clip › Field Recorder.</figcaption></figure>

### {{Clip > Field Recorder > Expand Channels to New Tracks}}

For each guide clip, finds the recording that was running at the same timecode and lays its channels on new tracks, one for each channel name (Boom, Lav 1 and so on), cut to the guide.

### {{Clip > Field Recorder > Expand Channels to New Tracks by Number}}

The same, with one track for each channel number. For recordings whose channels have no names.

### {{Clip > Field Recorder > Show Field Recorder Matches}}

Says what the selected guide clip plays of its source, by timecode, tape, scene and take, and lists every recording that holds it, with its channels. Nothing is changed. Use it when an expansion finds nothing.

### {{Clip > Field Recorder > Choose Field Recordings Folder...}}

The folder where the original recordings are. The status bar says how many of them carry timecode. Below it, the menu shows the chosen folder.

**Match Criteria**, the submenu at the bottom, says what must agree. Timecode always must. You can also ask for Shoot Date, Tape (Sound Roll), Scene, Take and File Name.

## Speech-to-Text

Whisper runs on this Mac. No audio leaves it.

<figure data-shot="win-menu-clip--speech-to-text"><figcaption>Clip › Speech-to-Text.</figcaption></figure>

### {{Clip > Speech-to-Text > Transcribe Selected Clips}}

Writes down the words of the selected clips, or of the clips on the selected tracks. The words belong to the audio file: every clip of that file shows them, and they are saved with the session. A file already transcribed with the same model is not done again.

### {{Clip > Speech-to-Text > Separate Clip by Word}}

Cuts the selected clips so that each word is a clip named after it.

### {{Clip > Speech-to-Text > Transcript...}}

Opens the transcript window: every word with its time. Click a word to go there.

### {{Clip > Speech-to-Text > Find in Transcripts...}}

<figure data-shot="ask-find-in-transcripts"><figcaption>The transcript window, with nothing transcribed yet.</figcaption></figure>

Opens the same window in its search field.

### {{Clip > Speech-to-Text > Transcription Lane}}

Shows the words on the clips, along the timeline. Choose it again to hide them.

The two submenus below them:

| Submenu | Choices |
|---|---|
| Model | Tiny, English only (75 MB), the fastest; Base, 99 languages (142 MB); Small, 99 languages (466 MB); Large v3 Turbo, 99 languages (547 MB), the best and the default. A model is fetched when first used, or with **Fetch the Chosen Model Now**. **Use Core ML (Neural Engine)** is faster on Apple silicon |
| Language | Any language, which the model detects by itself, or one of thirteen that you name. Choose it if you know it: detection can be wrong on short clips |

## Finding similar sounds

### {{Clip > Find Similar Sound}}

Finds every place in the session that sounds like a pattern. Select a clip, and select a time range in it; with no range, it takes 300 ms from the insert marker. The matches are marked on the timeline, each with how close it is, in percent. If the audio has not been analysed yet, the app says so; try again a moment later.

Use it to find every snare hit, every cough, or every use of a word.

### {{Clip > Next Similar Sound}}

Moves the insert marker to the next match.

### {{Clip > Previous Similar Sound}}

Moves it to the one before.

### {{Clip > Clear Similar Sound Marks}}

Removes the marks.

## Separate Stems

### {{Clip > Separate Stems...}}

Takes a mix apart into instruments, on this Mac. Each stem goes on a new track under the original, in a group. The original clip is muted.

<figure data-shot="ask-separate-stems"><figcaption>Separate Stems.</figcaption></figure>

| Field | Choices | What it does |
|---|---|---|
| Quality | Fast; Best | Fast gives drums, bass, vocals and other. Best gives drums, bass, vocals, guitar, piano and other, and takes about five times as long |
| Purity | Off; Light 30%; Standard 60%; Strong 90% | Cleans bleed and noise out of each stem. Strong is for sampling a part alone; Off is for remixing |
| What is left over | Keep a Residual track; No Residual track | With the Residual, all the stems add up to the original clip |
| MIDI | Audio stems only; Also convert each stem to MIDI | Drums, melody and harmony are each converted with their own method |

The models are fetched once, about 390 MB for Best, and each is checked before use. The dialog says whether a quality is ready or what it still needs. One Undo takes everything away.

**What it takes.** Under the introduction, the dialog works out the job for this Mac, and again each time you change a choice:

| Line | What it tells you |
|---|---|
| Length | How much audio is selected |
| Memory | The most the app will hold while it works. It goes with the Mac, not with the clip: a film takes no more than a song |
| Disk | What the working files take, what the finished stems take, and what is free. The working files are removed when the job is done, is cancelled or fails |
| Time | A first guess. After you have separated half a minute or more, it goes by how fast your Mac was |

**On the graphics processor.** The first time a model runs on your Mac, the app tries it on the graphics processor for a few seconds, beside the ordinary processors. If the result is the same and comes sooner, that model runs there from then on, and the processors stay free for what you play. If not, it runs as before. The stems are the same either way.

**When it won't fit.** If the disk has no room for the whole clip at once, the dialog says so and the button reads **Work in Sections**: the clip is separated a stretch at a time, and the stretches are joined with crossfades. If it won't fit that way either, the button stays grey and the dialog says how much space to free.

**While it works**, the window shows how far it is and about how long is left. **Cancel** stops it within two seconds at any stage, and the session is as it was.

## Convert to MIDI

These are also in the Track menu. With clips selected, each is converted. With tracks selected, every clip on a track goes to one MIDI track under it. The new track has an instrument, so you hear it at once.

<figure data-shot="win-menu-clip--convert-to-midi"><figcaption>Clip › Convert to MIDI.</figcaption></figure>

### {{Clip > Convert to MIDI > Convert Melody to MIDI}}

For one note at a time: a voice, a bass, a solo. Each note's pitch, start, length and velocity are read from the audio. A slide or a wide vibrato stays one note.

It also works on a band: the notes of the lead, the voice or instrument in front, are taken out of the whole. For the cleanest line, separate the stems first and convert the lead's own.

### {{Clip > Convert to MIDI > Convert Harmony to MIDI}}

For chords and everything else that sounds together: a piano, a guitar, strings, a pad. From a band you get every part, the bass and the lead with the chords.

### {{Clip > Convert to MIDI > Convert Drums to MIDI}}

For beats, from drums alone or out of a song. Each stroke goes to General MIDI's key for it, as hard as it was played, and a kit of twelve sounds plays them. Any drum instrument laid out the same way can take its place.

| Part | Key | Part | Key |
|---|---|---|---|
| Kick | C1 | Open hat | A♯1 |
| Side stick | C♯1 | Low tom | G1 |
| Snare | D1 | Mid tom | B1 |
| Clap | D♯1 | High tom | D2 |
| Closed hat | F♯1 | Crash | C♯2 |
| Pedal hat | G♯1 | Ride | D♯2 |

> **Tip** In a dense mix, use Separate Stems first, then convert each stem with the method that suits it.

### {{Clip > Convert to MIDI > Mute Source When Converting to MIDI}}

Ticked, the audio is muted as it is converted, in the same undo step. The app remembers this setting, so check it if a clip goes quiet after a conversion.

## MIDI

The editor itself is described in [The MIDI editor](#midi).

<figure data-shot="win-menu-clip--midi-editor"><figcaption>Clip › MIDI Editor.</figcaption></figure>

### {{Clip > MIDI Editor > Open Piano Roll}}

Opens the selected MIDI clip as a piano roll. With several selected, up to eight open together: click a note of one to bring it to the front, and press N to see only the front one.

### {{Clip > MIDI Editor > Open Drum Editor}}

Opens it as a drum grid, with a named row for each drum.

### {{Clip > MIDI Editor > Open Score}}

Opens it as notation.

### {{Clip > Insert MIDI Clip}}

Makes an empty MIDI clip on the selected track and opens it: over the time selection, or for the bar at the insert marker. An empty audio track gets Tonkori's synth.

### {{Clip > Capture MIDI}}

Keeps what you just played, though you were not recording. The last two minutes of playing are always held.

- **Into a session with clips:** the phrase lands on the selected track, or the first armed MIDI track, or a new one, in time with the session.
- **Into an empty session, stopped:** the app finds the tempo in your playing, sets the session to it, and starts your phrase at bar 1. What you played before the last pause is kept before the clip's start: drag the start back to see it.

### {{Clip > Quantise MIDI}}

Moves the notes of the selected MIDI clips to the grid of the editor. With notes selected in an open editor, only those move.
