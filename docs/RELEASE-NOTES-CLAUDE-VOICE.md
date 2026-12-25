# What's new: Claude by voice (Phase 4)

Branch 1, item 9. The plan is `docs/PLAN-CLAUDE-IN-DAW.md` (pull request #59). The owner's answer of 14 Dec: both voice
and typing. This builds on Phase 3 (pull request #70), Phase 1 (#69) and Phase 2 (#63).

## Built

| Item | Status | Tested by |
|---|---|---|
| Talk | **Built**: hold Talk (beside Send), speak, let go. The words appear as if typed: in Advise and Act they are sent; in Local they wait in the box and nothing is sent; in Off Talk is hidden. Its foot shows the input's level while it listens. A minute at most | Group 213, written first: where the words go in each mode; nothing heard is never sent. MIDI robot: JFK's "ask not" handed to the Assistant as if Talk had heard it waits in the box in Local with nothing sent, and in Advise goes to Claude as words only |
| Heard on this Mac | **Built**: Whisper turns the audio into words here, with the model and language chosen in Clip > Speech-to-Text. The audio never leaves the Mac; only the words can, and only in Advise or Act. With no model yet, it says where to get one. Under 0.3 s, quieter than -50 dBFS, or only Whisper's marks for no words ([BLANK_AUDIO], (music)) is nothing heard, and nothing is sent | Group 213: JFK's "ask not" heard through the Assistant's own path, at most one word wrong (with the model; the Mac's run requires it); too short, too quiet and no model each said plainly; Whisper's marks taken out |
| The input Talk listens to | **Built**: right-click Talk to choose one of the open device's inputs (the first, unless you choose). The listener copies that input only, into a buffer made before it starts (nothing allocated on the audio thread), and leaves its outputs silent | Group 213: the chosen input only, at the device's rate; its level; the limit; an input that is not open says so; silent outputs |
| A key | **Built**: Window > Talk to Claude, Option Space. Held: down listens, up sends. From the menu: once listens, again sends. Command ID 0x6011 | MIDI robot: from the menu, it listens and stops, and says plainly when no input is open |

## Deferred

| Item | Why |
|---|---|
| Claude's answers read aloud | Not asked for; the owner's answer was voice beside typing |
| A choice of key for Talk | Option Space for now; Settings > Keys can come with the next key work |

## Licences

No new dependency. Whisper (MIT) through whisper.cpp (MIT), already in the app for Speech-to-Text. No engine patch.
