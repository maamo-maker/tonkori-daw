# What's new: Claude where you work (Phase 3)

Branch 1, item 9. The plan is `docs/PLAN-CLAUDE-IN-DAW.md` (pull request #59). The owner's answer of 14 Dec: conversations
are kept with each session. This builds on Phase 1 (pull request #69) and Phase 2 (#63).

## Built

| Item | Status | Tested by |
|---|---|---|
| The conversation kept with the session | **Built**: the conversation is written beside the session after each exchange (Song.tki has Song.assistant.json), and the Assistant shows it and goes on from it the next time it opens on that session. It holds the words and the tools' results, never the key. Save As carries it to the new session's name; the old session keeps its own. New starts again and removes the kept one. "Keep with the session" turns it off (on unless you turn it off) | Group 212, written first: the file's name and place; a real exchange written and read back the same; no key in it; a conversation read back goes on; Save As; a missing or broken file is no conversation; the setting. Menus robot: the conversation is kept beside the robot's session, without the key |
| Ask Claude about this | **Built**: right-click a track > Ask Claude about > This track, or one of its plug-ins; right-click a clip > Ask Claude about this clip... The Assistant opens with "About track 2, "Vox"" above the box, and the question goes out saying what it is about, named by the numbers the tools use, so Claude reads it first. "Not about it" takes the line away | Group 212: a track, a clip, a plug-in, the master and the selection named as the tools number them; the question's form; the system prompt. Menus robot: from a track's menu, the question goes out about track 1 and the line clears |
| A key for the Assistant | **Built**: Window > Ask Claude... (Cmd Shift A) opens the Assistant with the cursor in its box, about what is selected: a clip, else the time selection, else a track | Menus robot: with a clip selected, Ask Claude... names that clip |

## Deferred

| Item | Why |
|---|---|
| Ask Claude from the mixer's insert slot | The track header's Ask Claude about menu lists the track's plug-ins; the mixer's slot menu is the next place for it |
| Phase 4 (voice beside typing) | Next, in the owner's order |

## Licences

No new dependency and no engine patch.
