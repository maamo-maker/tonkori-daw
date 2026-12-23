# Tonkori Immersive

Tonkori Immersive is the app's own object-based system. It is built on open standards: ITU-R BS.2051 for layouts, BS.2127 for rendering, BS.2076 for ADM, SOFA for headphones and ambiX for ambisonics.

> **Note** Tonkori Immersive is not Dolby Atmos and does not read or write Dolby's proprietary formats.

## The scene

A scene is made of beds, objects and an output layout. It is saved with the session.

- **A bed** is a multichannel track that plays to a fixed set of speakers.
- **An object** is a mono source with a position, a size and movement.
- **The output layout** is your room's speakers.

Eight layouts are built in: 2.0, 5.1, 7.1, 5.1.4, 7.1.4, 9.1.4 and 22.2 from BS.2051, and 9.1.6, Tonkori's own.

Everything plays to the **speaker bus**, a track named "Tonkori Immersive", which plays to the device outputs you choose.

## Make beds and objects

| To | Choose |
|---|---|
| Make a mono track an object | {{Track > Tonkori Immersive > Make Object}} |
| Make a multichannel track a bed | {{Track > Tonkori Immersive > Make Bed}}, then the layout |
| Make a 4, 9 or 16-channel track an ambisonic bed | {{Track > Tonkori Immersive > Make Ambisonic Bed}} |
| Take a track out of the scene | {{Track > Tonkori Immersive > Remove from Tonkori Immersive}} |

A bed in the output layout plays channel to channel. A bed in another layout is mapped by BS.2127's rules.

## The monitor

<figure class="wide" data-shot="win-immersive-monitor"><figcaption>The Tonkori Immersive window.</figcaption></figure>

{{Track > Tonkori Immersive > Tonkori Immersive Monitor...}} sets the output layout: a preset, or one edited into your own, with speakers added, removed, named and placed. Each speaker has a trim, a delay, a mute and a solo. You also choose the device output the speakers start at. On a MADIface, that is the first MADI channel of your speaker feeds.

Changing the layout while playing takes effect at once. Every edit is one undo step.

## The panner

{{Track > Tonkori Immersive > Panner...}} shows the room three ways: Top, Front and Side. The speakers stand where the renderer has them, and the object is a handle ringed by its size.

- Drag the handle to move the object in that view's two axes. A drag is one undo step.
- **Snap to Speakers** puts it on the nearest speaker within reach.
- **Size** is a slider.
- **Orbit...** writes a movement over the time selection: so many turns round the room.
- The window's **Automation** menu sets Read, Touch, Latch, Write or Trim for the position.

An object's X, Y, Z and Size are automation lanes, so a movement can also be drawn. A bounce equals playback at any buffer size.

## Monitoring

<figure class="wide" data-shot="win-immersive-monitor-section"><figcaption>The Monitor Section, in 7.1.4.</figcaption></figure>

{{Window > Tonkori Immersive Monitor Section}} chooses what you listen to.

- **Fold-down:** the output layout, or one it folds down to. 7.1.4 offers 5.1 and 2.0, for example. Every gain in the fold-down table is a cell you can edit, with **Back to the Documented Tables**.
- **Bass management.**
- **Speaker solo**, with Clear Solo.

### On headphones

Insert **Binaural** on the speaker bus to hear the layout on headphones. Each speaker goes through the head-related impulse responses for its direction. Its window chooses the HRTF set and the layout, and **Import Personal HRTF...** reads your own SOFA file.

## Ambisonics

- {{File > Import > Import B-format (ambiX or FuMa)...}} puts a recording on a new ambisonic bed track, decoded to your speakers. Change the layout and it decodes to the new one.
- {{File > Export > Export B-format...}} writes the scene, to third order, as ambiX or FuMa.
- {{File > Convert to Ambisonics...}} turns mono or stereo files into ambiX or FuMa, orders 1 to 3.

## Delivery

| To | Choose |
|---|---|
| Write the scene as ADM | {{File > Export > Export ADM BW64...}} |
| Bring an ADM file in | {{File > Import > Import ADM BW64...}} |
| Render the speaker bus to several layouts | {{File > Export > Tonkori Immersive Stems...}} |

**ADM BW64** carries each bed and object with its position, gain, extent and movement, at 48 kHz and 24 bits. Import puts each bed and object on a track of its own, in the scene, from the insertion point, as one undo step.

**Immersive stems** render the speaker bus to each layout you tick, from 5.0.2 to 9.1.6: one multichannel Broadcast Wave per layout, at 24 bits or 32-bit float, with each speaker named in the file.

## Loudness

Insert **Loudness Check** on the speaker bus and set **Layout** to Auto. It weighs each channel by its position as BS.1770 does: the side and rear speakers count 1.5 dB more than the front and the heights, and the LFE is left out. It measures layouts up to 22.2.

## How much your Mac can carry

<figure class="wide" data-shot="win-immersive-load-test"><figcaption>The Load Test.</figcaption></figure>

{{Help > Tonkori Immersive Load Test...}} measures on your own Mac and interface. Choose a number of objects, 128 for instance, and click **Run**.

## Try it

1. Select a mono track and choose {{Track > Tonkori Immersive > Make Object}}.
2. Open the monitor and choose 7.1.4.
3. Open the panner. Select four bars, click **Orbit...**, 1 turn, **Write**. Play and watch the handle go round.
4. Insert **Binaural** on the "Tonkori Immersive" track and listen on headphones.
