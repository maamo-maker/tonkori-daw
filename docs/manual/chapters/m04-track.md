# The Track menu

The Track menu makes tracks and buses, groups them, says how solo and pan behave, keeps and recalls presets, and frees processing power. Most of it is also on a track header's right-click menu.

<figure class="wide" data-shot="win-menu-track"><figcaption>The Track menu.</figcaption></figure>

<div data-ref="keyset"></div>

Click a track header to select a track. Shift-click or Command-click for more. Where a command needs tracks and none are selected, it uses the tracks of the selected clips.

## New tracks

### {{Track > Insert Audio Track}}

Adds an audio track at the bottom, named "Audio" and its number, and selects it.

### {{Track > New Instrument Track...}}

<figure data-shot="ask-new-instrument-track"><figcaption>Choose the instrument for the new track.</figcaption></figure>

Opens the plug-in search, showing instruments only. The one you choose goes on a new track named after it, its window opens, and every MIDI input that had nowhere to go is pointed at the track. Arm the track and play.

### {{Track > Insert MIDI Track}}

Adds a track for MIDI clips, with no instrument yet. Use it for MIDI that drives outside gear, or to choose the instrument later.

### {{Track > Insert Bus}}

Adds a bus: a track shown in the mixer's row of buses, that sums what is sent or routed to it. Use one for a reverb return, a drum group or a headphone mix. Any track's sends and output can then point to it. Any other track can take them too: see [Any track into any other](#tracks).

## Arm, solo, automation

### {{Track > Arm Selected Tracks}}

Arms the selected tracks for recording, or disarms them. All go to the opposite of the first one's state, with the tracks their mix groups link. If a track cannot be armed, the status bar says why, such as an input that is not there.

### {{Track > Solo Selected Tracks}}

Solos or un-solos the selected tracks, in the solo mode below.

### {{Track > Mute Selected Tracks}}

Mutes them, or lets them sound again.

### {{Track > Select All Clips on Selected Tracks}}

Every clip on the selected tracks is selected.

### {{Track > Duplicate Selected Tracks}}

Each selected track again below itself, with its clips, plug-ins, sends and automation.

### {{Track > Track Comment...}}

A note about the track. It shows in the Inspector and in the mixer's comments.

## Safe

A safe track does not answer when others are soloed, muted or armed together.

### {{Track > Safe > Solo Safe (Selected Tracks)}}

It goes on sounding when another track is soloed. For effect returns, and tracks that feed them.

### {{Track > Safe > Mute Safe (Selected Tracks)}}

It cannot be muted, by hand or by a group.

### {{Track > Safe > Record Safe (Selected Tracks)}}

It cannot be armed.

## Show

### {{Track > Show Volume Automation}}

Shows or hides the volume lane under the selected tracks. For other parameters, right-click the track and choose Automation.

## Solo Mode

Changing the mode takes every solo off, so nothing is left soloed by surprise. The mode belongs to the session.

<figure data-shot="win-menu-track--solo-mode"><figcaption>Track › Solo Mode.</figcaption></figure>

### {{Track > Solo Mode > Solo Mode: Latching}}

Each Solo button is on until you press it again. Several tracks can be soloed.

### {{Track > Solo Mode > Solo Mode: Exclusive}}

Soloing a track takes the others off. For going through a mix one track at a time.

### {{Track > Solo Mode > Solo Mode: Momentary}}

A track is soloed while you hold its button.

### {{Track > Solo Mode > Solo Mode: AFL (Solo Listen bus)}}

After-fader listen. The main mix goes on untouched. The soloed track is heard on the Solo Listen bus, after its fader and pan. For checking a part while a client hears the mix.

### {{Track > Solo Mode > Solo Mode: PFL (Solo Listen bus)}}

Pre-fader listen. The same, taken before the fader, so you hear a track whose fader is down. For checking a microphone before it is brought in.

### {{Track > Solo Mode > Solo Listen Output...}}

<figure data-shot="ask-solo-listen-output"><figcaption>Solo Listen Output.</figcaption></figure>

Where the Solo Listen bus plays: the master, or any hardware output, such as your headphones. The Solo Listen bus is never in an export.

## Pin and Hide

<figure data-shot="win-menu-track--pin-and-hide"><figcaption>Track › Pin and Hide.</figcaption></figure>

### {{Track > Pin and Hide > Pin Selected Tracks}}

Keeps the selected tracks at the top of the Edit window while the others scroll under them. Pin the guide vocal while you edit the choir.

### {{Track > Pin and Hide > Pin and Replace}}

Pins the selected tracks and unpins every other.

### {{Track > Pin and Hide > Unpin All Tracks}}

Unpins every track.

### {{Track > Pin and Hide > Hide Selected Tracks}}

Takes the tracks out of the Edit window and the mixer. Hidden tracks still play and still record. The status bar counts them.

### {{Track > Pin and Hide > Show All Tracks}}

Brings every hidden track back.

### {{Track > Pin and Hide > Track List...}}

Opens the list of every track, hidden ones included, with a tick for shown and one for pinned.

## Presets

Presets are kept in the session's own library and in a shared folder, so other sessions can use them.

<figure data-shot="win-menu-track--presets"><figcaption>Track › Presets.</figcaption></figure>

### {{Track > Presets > Save Track Preset...}}

<figure data-shot="ask-save-track-preset"><figcaption>Save Track Preset.</figcaption></figure>

Saves the selected track's plug-ins with their settings, its sends, fader, pan and output. **Automation** offers "Without automation" or "With its automation".

### {{Track > Presets > Recall Track Preset...}}

Opens a menu of the saved track presets. The one you choose replaces the track's own chain.

### {{Track > Presets > Add Factory Chain...}}

<figure data-shot="ask-add-factory-chain"><figcaption>The factory chains, by kind.</figcaption></figure>

Opens a menu of Tonkori's 56 ready-made chains, by purpose. Each shows the presets it is made of. The chain is added before the fader, after what is there already, on every selected track, in one undo step.

| Category | Chains |
|---|---|
| Vocals | 8 |
| Drums | 8 |
| Mastering | 7 |
| Creative | 5 |
| Broadcast & Delivery | 5 |
| Post & Dialogue, Bass, Guitars, Keys & Synths | 4 each |
| Strings & Orchestral, Mix Bus | 3 each |
| Immersive | 1 |

As an example, "Lead Vocal Pop" is a Channel Strip, an Opto Leveler, a De-esser, an Exciter and a Reverb, each with its preset loaded. Every chain is listed in [Factory chains](#chains).

### {{Track > Presets > Save Mixer Preset...}}

<figure data-shot="ask-save-mixer-preset"><figcaption>Save Mixer Preset.</figcaption></figure>

Saves every strip's fader, pan, mute, solo and sends, and the master. Use it to keep a mix before trying another.

### {{Track > Presets > Recall Mixer Preset...}}

Sets every strip from a saved mix, matched track by track. The status bar says how many strips were set. One Undo goes back.

## Groups and folders

Four things in Tonkori tie tracks together. They answer different questions.

| | What it does | Does it carry sound? |
|---|---|---|
| Group track | The tracks play into it. Its fader, plug-ins and sends are theirs together | Yes |
| Basic folder | Holds and folds tracks. Each keeps its own output | No |
| Mix or edit group | Links faders, mute, solo and arm, or selection and edits | No |
| VCA | One fader that raises and lowers others without moving them | No |

### {{Track > Group Tracks}}

Puts the selected tracks in a group track. They play into it.

### {{Track > Folder Tracks (Basic)}}

Puts the selected tracks in a basic folder. Nothing in the routing changes.

### {{Track > Ungroup Tracks}}

Takes the tracks out of the selected group or folder, and removes it. They play where the group played.

### {{Track > Fold / Unfold Group}}

Folds the selected track's group to one row, and opens it again.

### {{Track > New Basic Folder}}

Makes an empty basic folder. Drag tracks onto it.

### {{Track > New Routing Folder}}

Makes an empty group track. Tracks dragged under it play into it.

### {{Track > New Mix/Edit Group from Selected Tracks...}}

Links two or more tracks.

| Field | Choices |
|---|---|
| Name | The group's name |
| Links | Mix and edit; Mix (volume, mute, solo, record arm); Edit (selection and edits) |

A fader moves the others by the same number of decibels, so their balance is kept. Each link can be turned on or off afterwards in the Groups window.

### {{Track > Suspend All Groups}}

Ticked, every track moves on its own. Untick it to link them again. Use it to change one track of a group.

### {{Track > New VCA from Selected Tracks}}

Makes a VCA fader for the selected tracks. It adds its own gain to theirs, so their faders stay where they are and post-fader sends follow. A VCA has no sound of its own and no plug-ins.

### {{Track > Groups...}}

Opens the Groups window: every group and VCA, its tracks, and a tick for each thing it links.

## Making tracks from tracks

### {{Track > Separate Stems...}}

The same command as in the Clip menu, on every clip of the selected track. See [Separate Stems](#menu-clip--separate-stems).

### {{Track > Compute Spot Mic Positions...}}

Measures where each spot microphone stood, from a test signal, and sets its [Spot Aligner](#fx-stereo) for you.

1. On the day, make one clap or click at each spot microphone.
2. Put a Spot Aligner on each spot's track, with the main pair's track on its key input.
3. Select the time range of the claps and choose the command. A tight selection is best. In one longer than 20 seconds the loudest moments of each spot microphone are tried, and the clearest match counts.
4. A window lists each spot: its distance to each capsule of the main pair, and the place that gives. Tick the ones to apply and click **Apply**.

<figure data-shot="win-menu-track--convert-to-midi"><figcaption>Track › Convert to MIDI.</figcaption></figure>

### {{Track > Convert to MIDI > Convert Melody to MIDI}}

This and the three below are the same commands as in the Clip menu. With tracks selected, each track's clips go to one MIDI track under it. See [Convert to MIDI](#menu-clip--convert-to-midi).

### {{Track > Convert to MIDI > Convert Harmony to MIDI}}

For chords. See [Convert to MIDI](#menu-clip--convert-to-midi).

### {{Track > Convert to MIDI > Convert Drums to MIDI}}

For beats. See [Convert to MIDI](#menu-clip--convert-to-midi).

### {{Track > Convert to MIDI > Mute Source When Converting to MIDI}}

Mutes the whole track when a whole track is converted.

## Activate / Deactivate

<figure data-shot="win-menu-track--activate-deactivate"><figcaption>Track › Activate / Deactivate.</figcaption></figure>

### {{Track > Activate / Deactivate > Activate/Deactivate Track 1}}

Mutes or un-mutes the first track, with the tracks its mix groups link. The eight commands work on tracks 1 to 8, from the keyboard, without selecting anything. For muting parts by hand while the session plays.

### {{Track > Activate / Deactivate > Activate/Deactivate Track 2}}

The same for track 2.

### {{Track > Activate / Deactivate > Activate/Deactivate Track 3}}

The same for track 3.

### {{Track > Activate / Deactivate > Activate/Deactivate Track 4}}

The same for track 4.

### {{Track > Activate / Deactivate > Activate/Deactivate Track 5}}

The same for track 5.

### {{Track > Activate / Deactivate > Activate/Deactivate Track 6}}

The same for track 6.

### {{Track > Activate / Deactivate > Activate/Deactivate Track 7}}

The same for track 7.

### {{Track > Activate / Deactivate > Activate/Deactivate Track 8}}

The same for track 8.

## Pan Law

How much a centred sound is lowered, so that it does not get louder as it passes the middle. The law belongs to the session. Set it before you mix: changing it later changes the balance of everything that is not panned hard.

<figure data-shot="win-menu-track--pan-law"><figcaption>Track › Pan Law.</figcaption></figure>

### {{Track > Pan Law > Linear (0 dB centre)}}

A centred sound is not lowered. It plays bit for bit.

### {{Track > Pan Law > -3 dB centre}}

Equal power. A sound keeps its loudness across the room. The usual choice for stereo.

### {{Track > Pan Law > -4.5 dB centre}}

Between the two. The compromise of many large consoles.

### {{Track > Pan Law > -6 dB centre}}

Equal voltage. A sound keeps its level when the mix is summed to mono.

## Saving power

### {{Track > Freeze Selected Tracks}}

Renders the selected tracks through their plug-ins and rests the plug-ins, so they cost nothing. Sends, fader and pan stay live. The track shows that it is frozen. Choose it again to unfreeze: everything comes back as it was.

Freezing several tracks can be cancelled; those already done stay frozen. Recording must be stopped first.

### {{Track > Commit Selected Tracks...}}

<figure data-shot="ask-commit-selected-tracks"><figcaption>Commit.</figcaption></figure>

Renders each selected track as it plays, with clips, plug-ins, automation, fader and pan, to a new audio track right under it, with two seconds for tails. The new track plays to the same place. Its sends are not copied.

| Field | Choices |
|---|---|
| Source | Mute the source track; Leave the source track playing |

Freeze is for getting power back. Commit is for deciding: printing a sound, or handing the session to someone without your plug-ins.

## Tonkori Immersive

What these are for is in [Tonkori Immersive](#immersive).

<figure data-shot="win-menu-track--tonkori-immersive"><figcaption>Track › Tonkori Immersive.</figcaption></figure>

### {{Track > Tonkori Immersive > Make Object}}

Makes each selected track an object: a sound with a place and a size. It plays to the speaker bus, and X, Y, Z and Size become automation lanes.

### {{Track > Tonkori Immersive > Panner...}}

Opens the panner for the selected object: a room you drag the sound around in.

### {{Track > Tonkori Immersive > Make Bed}}

<figure data-shot="win-menu-track--tonkori-immersive--make-bed"><figcaption>Track › Tonkori Immersive › Make Bed.</figcaption></figure>

Makes each selected track a bed, in the speaker layout you choose from the submenu. A bed's channels go straight to their speakers.

### {{Track > Tonkori Immersive > Make Ambisonic Bed}}

Makes a track of 4, 9 or 16 ambiX channels an ambisonic bed, decoded to the session's layout.

### {{Track > Tonkori Immersive > Remove from Tonkori Immersive}}

Sends the selected tracks to the master again.

### {{Track > Tonkori Immersive > Tonkori Immersive Monitor...}}

Opens the monitor: the speaker layout, the outputs and the binaural headphones.

## Takes and video

### {{Track > Show/Hide Take Lanes}}

Opens the take lanes of the selected tracks, or folds them. See [Recording](#recording).

### {{Track > Remove Video}}

Takes the picture off the video track. The file is not touched, and one Undo brings it back.
