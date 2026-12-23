# The Assistant

The Assistant puts Claude inside the DAW. It works on names, settings and numbers. It never receives audio. It starts **Off** and stays Off until you choose otherwise.

Open it with {{Window > Assistant...}}.

## The four modes

<figure data-shot="win-assistant"><figcaption>The Assistant, off.</figcaption></figure>

| Mode | What it means |
|---|---|
| Off | No AI code runs. Nothing touches the network or the keychain |
| Local | Only what runs on this Mac. Claude is never contacted |
| Advise | Claude reads the session and answers or proposes. It is handed only the tools that read, and a change is refused even if it asks for one |
| Act | Claude can also change the session. Each change shows as a plan and waits for **Apply**. A removal always asks. Every change is one undo step |

The mode is read before every request and before every tool runs. Turning it down in the middle of an exchange stops it there.

In Act, a checkbox can waive the wait for ordinary changes. Removals still ask.

## Local: measure the mix

**Measure the mix** runs on the Mac alone. It measures the loop, or the whole session: loudness, true and sample peak, crest factor, left-right correlation, and ten octaves of spectrum.

## The mastering Assistant

**Master...** in the Assistant window also runs in Local mode, with no network. It measures the mix and proposes a chain for a target.

| Target | Loudness |
|---|---|
| Streaming | −14 LUFS |
| Loud | −9 LUFS |
| Broadcast, EBU R 128 | −23 LUFS |
| Tone and peaks only | No loudness target |

The chain it may propose: a Graphic EQ when the tone is far from the reference curve, a Compressor when the peaks need more than a limiter should do, and a Limiter with its gain and ceiling.

Nothing changes until you click **Apply**. Then the mix is measured again and the Limiter is trimmed. One Undo takes the whole chain away.

## Advise and Act: Claude

Claude works through a set of tools.

- **It can read:** the session overview (tracks, faders, pans, mutes, inserts, markers, loop, tempo), an insert's parameters, the mix's measurements, a track's clips, a clip's MIDI notes.
- **It can change, in Act:** a track's name, fader, pan, mute and solo; a send; a clip's position, length, name, gain, fades and mute; the loop and the transport. It can split a clip, add a track or a bus, add a marker, insert one of Tonkori's processors, set or bypass an insert's parameter, add or transpose MIDI notes, propose a master, and export the mix to the Exports folder.
- **It always asks before it removes:** an insert, a clip, MIDI notes.

An export by the Assistant goes only into the session's Exports folder, and never over a file that is already there.

## What leaves the Mac

In Advise and Act, your words and the tools' results leave the Mac: names, settings, numbers. Audio never does.

**What was sent**, in the Assistant window, shows every request and every answer, word for word.

## The key

**Set key...** takes an Anthropic API key and keeps it in the macOS keychain. It is sent only as a request's authorization header. It is in no file, no log and no request body.

> **Note** API use is billed by Anthropic to that key, separately from a Claude subscription.

## Try it

1. Open {{Window > Assistant...}} and choose **Local**.
2. Loop a chorus with [[Cmd L]] and click **Measure the mix**.
3. Click **Master...**, choose Streaming, read the proposal, and click **Apply**.
4. Press [[Cmd Z]]. The whole chain is gone.
