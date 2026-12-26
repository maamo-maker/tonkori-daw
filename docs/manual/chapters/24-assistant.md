# The Assistant

The Assistant answers inside the DAW, in one of two ways. **Tonkori LLM** is a language model that runs on this Mac and needs no connection. **Claude** answers over the internet, with your key. Either works on names, settings and numbers, and never receives audio. The Assistant starts **Off** and stays Off until you choose otherwise.

Open it with {{Window > Assistant...}}.

## The four modes

<figure data-shot="win-assistant"><figcaption>The Assistant, off.</figcaption></figure>

| Mode | What it means |
|---|---|
| Off | No AI code runs. Nothing touches the network or the keychain |
| Local | Only what runs on this Mac. Tonkori LLM answers, on any subject, and reads the session. Claude is never contacted |
| Advise | Claude reads the session and answers or proposes. It is handed only the tools that read, and a change is refused even if it asks for one |
| Act | Claude can also change the session. Each change shows as a plan and waits for **Apply**. A removal always asks. Every change is one undo step |

The mode is read before every request and before every tool runs. Turning it down in the middle of an exchange stops it there.

In Act, a checkbox can waive the wait for ordinary changes. Removals still ask.

## Local: Tonkori LLM

Type a question, or hold **Talk**, and Tonkori LLM answers in the same window. It can read the session: which track is loudest, what is on an insert, where the markers are.

It can also change the session. It always shows a plan first, and nothing happens until you click **Apply**. A removal always asks. Each approved plan is one Undo. For a model on this Mac the plan cannot be waived. To let it only read, open Settings > AI > Models and untick **Tonkori LLM may change the session**.

**Its models** are files of their own, downloaded once in {{Help > Tonkori LLM > Tonkori LLM Settings...}}, on the page **Models**:

| Model | For |
|---|---|
| Quick | Answers soon, and takes little memory |
| Deep | Answers better and slower, and needs much more memory |
| Search | Finds passages in the library by what they mean. Small, and worth having |

**Which model answers.** Automatic uses Deep when nothing is playing and it fits in memory, and Quick otherwise. You can fix it to one.

**The session comes first.** The model is a program beside Tonkori, at a lower priority. If it stops, the audio goes on. It waits while a take is recorded, unless you turn that off.

**Check This Mac...**, in {{Help > Tonkori LLM}}, measures how fast each model answers on this Mac and writes a report.

## The library

Tonkori LLM looks before it answers. It searches the shelves you have, answers from the pages it found, and puts a number after what rests on a page. Click a number to read that page. What no page has is marked **from memory, not checked**.

The page **Library**, in {{Help > Tonkori LLM > Tonkori LLM Library...}}, lists the shelves:

- **To download:** the encyclopedia in English and in French, music books, music theory, questions and answers on music, sound and film, songs, string quartets, harmonic analyses and jazz solos. Each is optional, and says its size and its licence.
- **Yours:** drop a PDF, an EPUB, a text, a MusicXML file or a MIDI file on the page. A copy is kept with the library.
- **Manuals:** the manuals that your other programs brought with them are found by themselves. For a program without one, Tonkori opens its maker's page. Save the PDF into the library's `manuals` folder and it is read in.
- **Tonkori's own:** this manual and the release notes. They are always there.

The shelves live in the library's folder, which can be on another drive. While the session plays or records from that same drive, the two encyclopedias are left alone.

## The notebook

Under every answer, **That's wrong...** keeps what is right, and **Remember this...** keeps anything else. Your notes are read before every shelf, and shown as yours. {{Help > Tonkori LLM > Tonkori LLM Notebook...}} lists them, and there you change or remove one.

## The Tonkori LLM window

{{Window > Tonkori LLM...}} is for general questions and needs no session. Its conversations are kept on this Mac, can be searched, and are removed one by one. **Think longer** hands the question to Deep. **Use this in the session** carries an answer to the Assistant.

## The exam

{{Help > Tonkori LLM > Run the Exam...}} measures what a model can be trusted with on this Mac: 49 tasks in sessions made for it, never yours, then some 135 questions with the library and without it. A program marks them. Every answer is kept as it comes, so you can stop it and go on another day. While you record, it waits.

| Half | Passed when |
|---|---|
| The desk | 90 % of facts, 85 % of single changes, 70 % of short plans, 80 % of what is not there, and every time that it must ask first |
| The world | 80 % right with the library, and at most 5 % made up |

A model below the marks of a half is not offered for that half. Settings > AI > Upgrades says so, and has **Use it anyway**.

On the page **By ear**, two models' answers to twelve open questions stand side by side without their names. You pick one, or neither.

To add a question of your own, click **That's wrong...** under an answer and fill in **Add to my exam**. Every later model is asked it.

## Newer models

{{Help > Tonkori LLM > Tonkori LLM Upgrades...}} lists newer models that were tried for Tonkori. The list is looked for once a month, or when you click **Look now**. With Unplugged on it is never looked for by itself.

1. **Download** puts the new model beside the old one, which goes on answering.
2. **Exam...** lets the new one sit the exam.
3. **Compare...** sets the two side by side, question by question, and says better, about the same or worse.
4. **Put the new one in its place** makes it answer from then on. **Go Back** returns to the one before.

A model's file is removed only when you remove it. Your notebook, your library and your own exam questions stay as they are.

## Unplugged

**Unplugged**, on the page Settings > AI, is one switch for the whole app: with it on, nothing in Tonkori leaves this Mac. Advise and Act are greyed, downloads stop, Ableton Link goes off, and the web pages in Help are greyed. Tonkori LLM goes on answering, from its library. The switch stays on the next time you open Tonkori.

It cannot close a connection that another maker's plug-in opens by itself.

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
5. With the model **Quick** downloaded, ask in the same window: *Which track is the loudest?*
6. Ask *Bring the bass down 2 dB*, read the plan, and click **Apply**. [[Cmd Z]] takes it back.
7. Open {{Window > Tonkori LLM...}} and ask *What does the Reverb's Diffusion do?* The number under the answer opens this manual's page.
