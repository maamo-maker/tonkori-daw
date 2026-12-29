# The Window menu

The Window menu opens every window that is not the Edit window, and keeps arrangements of them. Transport and edit keys work from all of them. Choosing an open window's command again closes it.

<figure class="wide" data-shot="win-menu-window"><figcaption>The Window menu.</figcaption></figure>

<div data-ref="keyset"></div>

## The main window

### {{Window > Show/Hide Inspector}}

The panel at the right of the Edit window. It shows what is selected: a clip, a track, or the session.

### {{Window > Show/Hide Mixer}}

Opens the mixer: in its own window, or docked. See [The mixer](#mixer).

### {{Window > Dock Mixer in the Main Window}}

Ticked, the mixer sits under the tracks. Unticked, it floats and can go to another screen.

### {{Window > Classic Console}}

Turns the mixer into long strips with an EQ and a dynamics module on each channel, every knob showing. Turning it on adds the two modules to every channel, switched out, so nothing sounds different until you switch one in. It is one undo step.

<figure class="wide" data-shot="win-classic-console"><figcaption>The Classic Console.</figcaption></figure>

## Mixer Layout

<figure data-shot="win-menu-window--mixer-layout"><figcaption>Window › Mixer Layout.</figcaption></figure>

### {{Window > Mixer Layout > Fold the Tracks Band}}

Folds the top row of the desk, the tracks and inputs, to its title.

### {{Window > Mixer Layout > Fold the Buses Band}}

Folds the middle row, the buses and returns.

### {{Window > Mixer Layout > Fold the Outputs Band}}

Folds the bottom row, the outputs.

### {{Window > Mixer Layout > Wide Mixer Strips}}

Makes every strip wider: names in full and meters easier to read.

### {{Window > Mixer Layout > Fold Every Strip's Inserts}}

Hides the insert slots on every strip. The plug-ins go on working.

### {{Window > Mixer Layout > Fold Every Strip's Sends}}

Hides the sends.

### {{Window > Mixer Layout > RMS with +3 dB Alignment}}

Adds 3 dB to the RMS reading, so that a sine reads the same on RMS and on peak, as AES17 has it.

### {{Window > Mixer Layout > Overs}}

<figure data-shot="win-menu-window--mixer-layout--overs"><figcaption>Window › Mixer Layout › Overs.</figcaption></figure>

How many full-scale samples in a row light the over lamp: 1 to 10. One is the strictest. Three is a common choice for a master.

## Tools

### {{Window > Floating Transport}}

A large counter with the transport's buttons, for reading across a room.

<figure data-shot="win-transport"><figcaption>The Floating Transport.</figcaption></figure>

Click the counter for the next display: timecode, bars and beats, both, or minutes and seconds. Right-click to choose one. Double-click to type a place to go to. The figures grow with the window.

### {{Window > RME TotalMix FX...}}

Shows TotalMix FX's mixer in the app, over Global OSC. See [The interface and TotalMix FX](#rig).

<figure class="wide" data-shot="win-totalmix"><figcaption>The TotalMix FX window, before TotalMix FX has answered.</figcaption></figure>

### {{Window > Capture a Space...}}

Records the sound of a real room for the Space reverb.

<figure data-shot="win-capture"><figcaption>Capture a Space.</figcaption></figure>

| Field | What it is |
|---|---|
| Loudspeakers | One speaker, or true stereo: the left speaker's sweep, then the right's |
| Left microphone, Right microphone | The inputs. Right can be None, for mono |
| Sweep | The length of the sweep. Longer is quieter in noise |
| Reverb tail | How long to go on listening after it. Longer than the room rings |
| Name | The space's name in the library |

Put the loudspeaker where a player would be and the microphones where a listener would be. **Capture** plays the sweep, records it and works out the room. It is saved in the library and can be loaded in Space at once. If a microphone hears nothing, the window says which thing to check.

### {{Window > Power...}}

Where the processing goes.

| Control | What it does |
|---|---|
| Tracking | A small buffer, 64 samples: the lowest delay, for playing through the app's own monitoring and plug-ins |
| Mixing | A large buffer, 1,024 samples: the most plug-ins. With monitoring in TotalMix FX it is safe while recording too |
| The line under them | The load now, the cores on audio, the engine's word length, and how far ahead files are read |
| The list | Every track, the costliest first, with its heaviest plug-in. The rows change places as the load changes, and stay where they are while the pointer is on a Freeze button |
| Freeze | Renders the track's plug-ins once and switches them off. Fader, pan and sends stay live |

<figure class="wide" data-shot="win-power"><figcaption>The Power window.</figcaption></figure>

### {{Window > Performance...}}

Measures while it is open. Open it when you hear a click, to see whether it was the Mac.

| Part | What it shows |
|---|---|
| Audio | The last 10 seconds. Each bar is one block of sound against its deadline: a bar over the line is a click. Under it, the mean, the worst, and how many were late since play started |
| Drawing | The last 600 refreshes of the screen, how many were on time, and the worst stall. A late refresh is never heard |
| Heaviest tracks | Their plug-ins' share of the deadline |
| Memory | What the app holds, and how much it has grown since you opened the window |
| Reset | Clears the charts and starts again |

<figure class="wide" data-shot="win-performance"><figcaption>The Performance window.</figcaption></figure>

### {{Window > Assistant...}}

Opens the Assistant. It is off until you turn it on. See [The Assistant](#assistant).

### {{Window > Ask Claude...}}

Opens the Assistant with a question begun about what is selected: the clip, the stretch of time, or the track. Finish the sentence and press Return. In Local, Tonkori LLM answers it.

### {{Window > Talk to Claude}}

Hold the key, speak, and let go. The words are heard on this Mac by its own speech recognition and typed into the Assistant. Only the words are sent, never the sound. In Local they go to Tonkori LLM and stay on this Mac.

### {{Window > Tonkori LLM...}}

A window for general questions to the model that runs on this Mac. It needs no session and no connection. See [The Assistant](#assistant).

### {{Window > Listen Mode}}

Turns the screen dark, except for the position, the time, and a faint outline of what has played. The transport keys work. A click, or [[Esc]], comes back.

<figure class="wide" data-shot="main-listen"><figcaption>Listen Mode.</figcaption></figure>

## Arrangements and text

### {{Window > Window Configurations}}

<figure data-shot="win-menu-window--window-configurations"><figcaption>Window › Window Configurations.</figcaption></figure>

Ten places to keep an arrangement of windows. **Store** keeps which tool windows are open and where, where the main window is, and whether the Inspector and the mixer show. **Recall** puts them back, moved onto a screen you have if one is missing. **Rename** gives a place a name: Editing, Mixing, Writing. **Clear** empties it. An empty place says so in the menu and does nothing when you recall it.

### {{Window > Text Size}}

<figure data-shot="win-menu-window--text-size"><figcaption>Window › Text Size.</figcaption></figure>

Four sizes for the text of every window: Standard, Large, Larger and Largest.

### {{Window > Text Size > Larger Text}}

The next size up.

### {{Window > Text Size > Smaller Text}}

The next size down.

## Libraries and lists

### {{Window > Content Browser}}

Your library folder, one folder at a time, or every file under it whose name has the text you type.

<figure class="wide" data-shot="win-content-browser"><figcaption>The Content Browser.</figcaption></figure>

| Control | What it does |
|---|---|
| Up | The folder above |
| Library Folder... | Chooses the folder |
| Audition | Plays the file by itself, with the session playing or stopped |
| Insert | Places it at the insert marker on the selected track. Double-click does the same. A clip group, a track preset or a mixer preset is put where it belongs |
| Reveal | Shows it in the Finder |

### {{Window > Routing}}

Which track goes where, on one sheet: outputs and sends, made and changed with a click. See [The Routing window](#tracks).

### {{Window > Shared Project}}

The stems of a song that several people make, each in its maker's name. See [Shared projects](#shared).

### {{Window > Clip Launcher}}

The session's clips in a grid of tracks and scenes, each ready to start on the next bar. See [The clip launcher](#launcher).

### {{Window > Sketch}}

A pad for ideas, saved with the session. See [The Sketch window](#launcher).

### {{Window > Actions List...}}

Every action in one list, to run it or to give it a key. The same as {{Actions > Actions List...}}. See [Actions, macros and scripts](#actions).

### {{Window > Script Console...}}

Where scripts are written and run. The same as {{Actions > Script Console...}}.

### {{Window > Reference Strip}}

A finished recording beside your mix, at the same loudness.

<figure data-shot="win-reference-strip"><figcaption>The Reference Strip.</figcaption></figure>

**Load Reference...** loads it, whatever its length. The strip reads it once in the background and measures its loudness on the way, which takes up to half a minute for each hour. It is played from a working copy on the Mac's own disk (about 1.4 GB an hour at 48 kHz), which goes when you load another one or close the session. **A Mix** and **B Reference** switch what you hear. **Match loudness** turns the reference up or down to the mix's loudness, so you compare the sound and not the level; the strip shows both figures and the gain it applied. **Starts at session time** lines up its chorus with yours. The reference is never in an export.

### {{Window > Reference A/B}}

Switches between the two from the keyboard or the menu.

### {{Window > Track List...}}

Every track, hidden ones included.

| Column | What it does |
|---|---|
| Show | Untick to hide a track. It goes on playing |
| Pin | Keeps the track at the top of the Edit window while the others scroll |
| Track | Its name. Click to go to it |

<figure data-shot="win-track-list"><figcaption>The Track List.</figcaption></figure>

### {{Window > Groups...}}

Every mix group and edit group, with its tracks. A tick in a column links that property for the whole group. Right-click a group to select its tracks, add the selected ones, or delete it.

| Column | What it links |
|---|---|
| On | The group itself. Untick it to move one track alone, and tick it again |
| Vol | Faders, which keep their differences |
| Mute, Solo, Arm | The buttons |
| Edit | Selections and edits: a cut on one track cuts them all |
| Group, Tracks | The group's name, and who is in it |

<figure data-shot="win-groups"><figcaption>The Groups window.</figcaption></figure>

### {{Window > Clip List...}}

Every clip and file of the session, used or not, with its track, start, length and file.

| Control | What it does |
|---|---|
| Filter | Type part of a name, a track or a file |
| Replace selected clips with this | Puts the chosen file in place of the clips that are selected in the Edit window, with their positions and lengths |

<figure class="wide" data-shot="win-clip-list"><figcaption>The Clip List.</figcaption></figure>

## Metering

### {{Window > Meter Bridge}}

Meters for reading across the room.

| Part | What it shows |
|---|---|
| Scale | Digital peak, true peak, VU, four PPMs, K-20, K-14, K-12 or RMS |
| Reference | The level that reads 0 VU: −18 for EBU, −20 for SMPTE, or −14, −12, −9 |
| The two needles | VU, left and right |
| The goniometer and the bar under it | The stereo picture, and its correlation |
| The spectrum | The master, from 31 Hz to 16 kHz |
| max peak, true peak | The highest since you last clicked it |
| The row of bars | One for each track, in its colour |

<figure class="wide" data-shot="win-meter-bridge"><figcaption>The Meter Bridge.</figcaption></figure>

### {{Window > Loudness Meter}}

The master's loudness and true peak as it plays.

| Reading | What it is |
|---|---|
| The large figure | Integrated: the whole programme since the reset, with the distance to the target |
| Momentary | The last 0.4 seconds |
| Short-term | The last 3 seconds |
| Max S | The loudest 3 seconds |
| Range (LRA) | How far apart the soft and the loud parts are |
| True peak max | The highest peak, between the samples too |
| The menu | The target: EBU R128, ATSC A/85, Apple Music, Spotify and YouTube, or Netflix dialogue |
| Reset | Starts again. A double-click on the figure does the same |

For a verdict and a report, use [Loudness Check](#fx-meters--loudness-check).

<figure data-shot="win-loudness"><figcaption>The Loudness window.</figcaption></figure>

### {{Window > Measure Loudness (Live Re-render)...}}

Renders the loop, or the whole session, through the master and measures it: integrated loudness, range and true peak, by BS.1770. No file is written. It is faster than playing the session through, and gives the figures an export would have.

## Picture, CD and logs

### {{Window > Show/Hide Video Window}}

The picture, following the playhead. See [Video](#video).

### {{Window > Marker List}}

The same window as in the Markers menu. See [The Markers menu](#menu-markers).

### {{Window > CD / DDP}}

The same window as in the File menu. See [CD Mastering](#menu-file--cd-mastering).

### {{Window > Take Log}}

Every take, with its track, place, length and time of recording, and your notes. It exports as CSV.

<figure class="wide" data-shot="win-take-log"><figcaption>The Take Log.</figcaption></figure>

### {{Window > Session Notes}}

A pad for lyrics, directions and what to do next. It stays over the arrangement, and its words are kept in the session.

| To | Do this |
|---|---|
| Make a line a title or a heading | **Title** [[Opt Cmd 1]], **Heading** [[Opt Cmd 2]]. Press it again for plain text, or [[Opt Cmd 0]] |
| Make words bold | Select them and press **Bold** [[Cmd B]]. With nothing selected, what you type next is bold |
| Change the size of the type | **A-** and **A+** |
| Take a change back | [[Cmd Z]] while you are in the pad. The session's own Undo is not touched |

The window opens where this session last had it, at the size it had, and comes back by itself if it was open when you saved.

### {{Window > Plug-in Manager...}}

The same window as in the Plug-ins menu. See [The Plug-ins menu](#menu-plugins--the-library).

## Video Tracks

<figure data-shot="win-menu-window--video-tracks"><figcaption>Window › Video Tracks.</figcaption></figure>

### {{Window > Video Tracks > Video Tracks...}}

The window where picture is laid out in clips, on more than one track.

| Button | What it does |
|---|---|
| New Video Track | Adds a track |
| Add Clip... | Places a video file at the playhead |
| Split | Cuts the clip under the playhead |
| Delete | Removes the selected clip |
| Video Universe | The overview of the whole picture |
| Monitor | The picture itself |

<figure class="wide" data-shot="win-video-tracks"><figcaption>The Video Tracks window.</figcaption></figure>

Right-click a track for playlists, mute and the video satellite. Right-click a clip to split it at the playhead, nudge it by a frame, move it to the playhead, relink it to another file, or delete it.

### {{Window > Video Tracks > Video Monitor}}

The picture of the video tracks, in a window of its own.

### {{Window > Video Tracks > Video Universe}}

An overview of the whole picture, for going anywhere in a reel with one click.

### {{Window > Video Tracks > New Video Track}}

Adds a video track.

### {{Window > Video Tracks > Add Video Clip at Playhead...}}

Places a video file on the selected video track at the playhead.

### {{Window > Video Tracks > Split Video Clip at Playhead}}

Cuts the video clip under the playhead.

### {{Window > Video Tracks > Export Broadcast MXF (IMX, DNxHD 440)...}}

The same command as in the File menu. See [Export](#menu-file--export).

## Immersive

### {{Window > Tonkori Immersive Monitor Section}}

The monitoring for immersive work.

| Control | What it does |
|---|---|
| Speaker set | Hear every speaker, or folded down to 5.1 or 2.0 on the same system |
| Bass management | Sends the low end of the main speakers to the subwoofer, below the frequency you set |
| LFE | The level of the low effects channel |
| The speaker buttons | Solo one speaker, by its name in the standard: M is ear height, U is above, and the number is the angle, + to the left. **Clear Solo** ends it |
| Headphones | A pair of outputs for the binaural render |
| Headphones HRTF... | Whose ears it uses |
| The tables | The coefficients of each fold-down. Click one to change it |
| Back to the Documented Tables | Undoes your changes |

<figure class="wide" data-shot="win-immersive-monitor-section"><figcaption>The Tonkori Immersive Monitor Section.</figcaption></figure>
