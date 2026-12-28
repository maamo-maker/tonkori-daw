# Video

Picture lives on tracks of its own, above the audio. The transport, the timecode and every edit follow it.

## Import

{{File > Import > Import Video...}} [[Opt Cmd O]] takes MOV, MP4, M4V, MXF, AVI, MKV and WebM, in ProRes, DNxHD and DNxHR, H.264, HEVC, MPEG-2, DV, Motion JPEG and others.

The video gets its own track with thumbnails, above the audio tracks. Its sound can come in on one track, or with its channels on tracks of their own. A 5.1 movie gives you "L R" in stereo, and "C", "LFE", "Ls" and "Rs" in mono.

A clip already in the session is split the same way with {{Clip > Split Channels}}.

## Watching

{{Window > Show/Hide Video Window}} [[Opt Cmd 9]] opens the picture in a window of its own. The **Video Monitor** can burn the timecode into the picture.

The picture is shown at the playhead minus the output latency, and minus a sync offset that you set in {{Tonkori DAW > Latency & Sync...}}. Use the offset to line the picture up with what you hear on your monitors.

## Video tracks

<figure class="wide" data-shot="win-video-tracks"><figcaption>The Video Tracks window.</figcaption></figure>

{{Window > Video Tracks}} manages them: more than one video track, playlists on a track, and the **Video Universe**. {{Track > Remove Video}} takes the picture out of the session.

## The session's timecode

A session has a frame rate and a start timecode, set in the Inspector's **Session** panel: 01:00:00:00 for picture, for instance. Every timecode display and entry uses them. The rates are listed in [AAF, OMF and timecode](#interchange).

The **Film Scoring** template opens with picture at 01:00:00:00 at 24 fps, stems by section, a click, and reels marked.

## Export

{{File > Export > Export Video...}} [[Opt Shift Cmd R]] writes the picture with your mix.

| Codec | Variants | Container |
|---|---|---|
| ProRes | Proxy, LT, 422, HQ, 4444, 4444 XQ | MOV or MXF |
| DNxHR | LB, SQ, HQ, HQX, 444 | MOV or MXF |
| H.264 or HEVC | Through the Mac's hardware encoder | MOV or MP4 |
| Original picture | Copied untouched. Only the sound is replaced | As the source |

The sound is 24-bit or 32-bit PCM with ProRes and DNxHR. Timecode is written into the file. Pictures up to 8K (7680 wide) are supported, and ProRes 4444 at 12 bits where the Mac's own encoder offers it.

{{File > Export > Export Broadcast MXF (IMX, DNxHD 440)...}} writes the broadcast MXF formats.

## Try it

1. Choose {{File > New Session}} and the **Film Scoring** template.
2. Press [[Opt Cmd O]] and choose a QuickTime file.
3. Press [[Opt Cmd 9]] for the picture, and play.
4. When the cue is mixed, press [[Opt Shift Cmd R]] and choose **Original picture** to replace only the sound.
