# Tracks, groups and folders

There is one kind of track. What it holds and where it sends its sound decide what it is: an audio track, an instrument, a bus, a group. A session holds up to 4,096 tracks.

## Make tracks

| To | Choose |
|---|---|
| Add an audio track | {{Track > Insert Audio Track}} [[Cmd T]] |
| Add an instrument track | {{Track > New Instrument Track...}}, then pick the instrument |
| Add a MIDI track | {{Track > Insert MIDI Track}} [[Shift Cmd T]] |
| Add a bus | {{Track > Insert Bus}} [[Opt Cmd T]] |

An instrument track routes your MIDI inputs to its instrument. Drag a header to reorder tracks.

| To | Keys |
|---|---|
| Arm the selected tracks | [[Shift C]] |
| Solo the selected tracks | [[Shift S]] |
| Activate or deactivate tracks 1 to 8 | [[F1]] to [[F8]] |
| Delete a track | select its header, then [[Delete]] |
| Duplicate a track | click its header, then [[Cmd D]] |

## Any track into any other

Every track can hold audio and MIDI together, play into any other track, and take sends from any other track. Nothing has to be made a bus first.

| To | Do this |
|---|---|
| Play a track into another | The strip's output menu, **Another track** |
| Send a track to another | **+ send**, then **Another track** |
| See and change it all at once | {{Window > Routing}} |
| Put a track among the buses in the mixer | Right-click its header or its strip, **Show as a Bus** |
| Put it back | **Show as a Track** |

What comes into a track is added to what is on it, at the top of its chain: its inserts, its fader and its sends then act on all of it. So a guide vocal can be recorded on the track the doubles play into, and a drum loop can lie on the drum bus.

- **Notes travel too.** A MIDI track with no instrument of its own plays the instrument on the track it plays into. Several such tracks can share one instrument.
- **An instrument leaves audio alone.** An audio clip on an instrument's track, or a track that plays into it, is heard beside the instrument. An instrument that takes audio, such as a vocoder, gets it instead.
- **A loop is refused.** A track that would hear itself, directly or the long way round, is not offered, or is grey with the reason beside it.
- **Show as a Bus** changes where the strip stands and takes away the record button. The sound does not change.
- A track that nobody sends to any more goes back to being as it was.

### The Routing window

<figure class="wide" data-shot="win-routing"><figcaption>Every track's sound on a row, every place it can go in a column.</figcaption></figure>

A row is where the sound comes from. A column is where it goes: the main output first, then the buses, then the other tracks. A **square** is the track's output. A **disc** is a send, filled as high as its level. A small bar in front of it means before the fader.

| To | Do this |
|---|---|
| Make a send, or take it off | Click |
| Set its level | Drag it up or down. [[Shift]] for fine steps |
| Set the output | Option-click, or click in the Main Output column |
| Before the fader, mute, a level by its number | Right-click |
| Select a track | Click its name |

The line at the bottom says what is under the mouse. A place struck through would make a loop. Everything here is one step of Undo.

## Copy a track

Right-click a track and choose **Duplicate track...** to decide whether the copy takes the comment, the warp settings and the ARA editors with it. **Comment...** keeps a note with the track.

## Group tracks

Select tracks and choose {{Track > Group Tracks}} [[Cmd G]]. A group track appears above them and sums them through its own fader and plug-ins. Fold it to see one row with a summary of its tracks' clips. Groups nest, and you can drag tracks in and out. [[Shift Cmd G]] ungroups.

## Folders

A group track is a **routing folder**: its tracks play through it. A **basic folder** only holds, nests and folds tracks. Each track inside keeps its own output, the folder carries no audio and has no mixer strip, and its mute and solo act on the tracks inside.

| To | Choose |
|---|---|
| Put the selected tracks in a basic folder | {{Track > Folder Tracks (Basic)}} [[Ctrl Opt Cmd G]] |
| Make an empty folder | {{Track > New Basic Folder}} or {{Track > New Routing Folder}} |
| Fold or unfold | {{Track > Fold / Unfold Group}} |

## Mix groups and edit groups

{{Track > New Mix/Edit Group from Selected Tracks...}} [[Opt Shift Cmd G]] links tracks without routing them anywhere.

- **A mix group** links volume, mute, solo and record arm, at every button, key and control surface. Volume is relative: a fader moved by 3 dB moves the others by 3 dB. Mute safe and record safe still hold.
- **An edit group** links selection. Selecting a member selects the others, and selecting a clip selects the clips lined up with it. Delete, Cut, nudges, fades and drags then act on all of them.

{{Window > Groups...}} lists each group with its links to switch on and off. Right-click a group there to select its tracks, add the selected tracks or delete it. {{Track > Suspend All Groups}} lets each track move on its own until you turn it off again. Right-click a track and choose **Leave group** to take it out.

## VCA faders

{{Track > New VCA from Selected Tracks}} makes a VCA track. Its fader raises or lowers its tracks without moving their own faders, exactly in dB, in playback and in every render.

- Its automation lane plays through its tracks.
- Pre-fader sends are untouched. Post-fader sends follow.
- Right-click the VCA and choose **Add the selected tracks to this VCA**. Right-click a track and choose **Leave** the VCA.
- Deleting a VCA returns its tracks to their own level.

## Pin and hide

{{Track > Pin and Hide}} keeps long sessions in hand.

- **Pinned** tracks stay at the top of the Edit window while the rest scrolls.
- **Hidden** tracks leave the Edit and Mixer windows. They still play and record.
- {{Window > Track List...}} [[Ctrl Opt Cmd T]] shows every track with Show and Pin.

## Solo modes and safes

{{Track > Solo Mode}} chooses how solo behaves.

| Mode | What it does |
|---|---|
| Latching | Solos add up until you clear them |
| Exclusive | A new solo clears the last |
| Momentary | A track is soloed while you hold its button |
| AFL | The main mix is left alone. The Solo Listen bus hears the track after its fader |
| PFL | The same, before its fader |

**Solo Listen Output...** chooses where the Solo Listen bus plays. Right-click a track and choose **Safe and lock** for solo safe, mute safe, record safe and a lock on its record arm.

## Freeze

Freezing takes a track's plug-ins off the processor. {{Track > Freeze Selected Tracks}} renders the track's plug-ins, up to its fader, once to a 32-bit float file and switches them off. The fader, pan and sends stay live.

- Freeze is also on the track header, the mixer strip and in the Power window.
- Editing the track's clips unfreezes it.
- Cancel during the render leaves the track live.
- A frozen track stays frozen across launches, and Undo unfreezes it.
- Any track can be frozen, whatever its routing: one that feeds a headphone mix, one that plays to a bus. The headphone mix still hears it, and moving its fader does not change what the musician hears.
- A bus freezes too. What plays into it, by a send or by its output, is rendered with it, and those tracks keep their other sends. Changing anything that feeds a frozen bus (a clip, a plug-in, a send, a fader that comes before the send, a mute) unfreezes it, and the status line names the track.
- If the plug-ins in the frozen part change (one taken out, say), Tonkori freezes the track again at once, the frozen part ending before the first send. One Undo takes back the change and the new freeze together.

## Commit

{{Track > Commit Selected Tracks...}} renders each track as it plays, with clips, plug-ins, automation, fader and pan, onto a new track under it. The source is muted only if you tick **Mute Source**.

## Track presets and chains

{{Track > Presets}} saves and recalls a track's setup, and the whole mixer's. **Add Factory Chain...** puts one of 55 ready chains on a track. One of them, **Prooimion**, places a microphone and then its preamp in one slot. See [Microphones, preamps and originals](#fx-colour).

## Pan law

{{Track > Pan Law}} sets the session's pan law: linear, the default, or a centre of −3, −4.5 or −6 dB. It applies to every track and bus, and to tracks added later. It is kept with the session and is one undo step. Linear keeps the unity path bit-exact.

## Try it

1. Select four drum tracks and press [[Cmd G]]. Fold the group.
2. Select the group and two more tracks, and choose {{Track > New VCA from Selected Tracks}}.
3. Lower the VCA by 6 dB. The tracks' own faders have not moved.
