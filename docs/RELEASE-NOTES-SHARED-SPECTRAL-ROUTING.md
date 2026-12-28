# What's new: shared projects, spectral editing, and one kind of track with any routing

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| One kind of track, any routing | Any track can hold audio and MIDI together, play into any other track, and take sends from any other, beside what is on it. The output menu and **+ send** have **Another track**. Only a loop is refused, directly or the long way round, with the reason beside it | Self-test 238, robot `filemenu` |
| The Routing window | Window > Routing. A row is a track's sound, a column is where it can go. Click for a send, Option-click for the output, drag a send for its level. The line below says what is under the mouse. Every change is one step of Undo | Robot `filemenu` |
| Show as a Bus, Show as a Track | On a track's header and its mixer strip. A bus is a track shown among the buses, without a record button. The sound is the same to the sample | Self-test 238, robot `filemenu` |
| Notes along an output | A MIDI track with no instrument plays the one on the track it plays into. Several tracks can share an instrument | Self-test 238 |
| Stems that add up | File > Export > Export Stems has **What plays to the master**: each bus, group or track that reaches the master directly, with everything that goes into it. Their sum is the mix, checked to the last bits of a 32-bit file with outputs, sends and a side-chain in play | Self-test 238 |
| Spectral Editor | Clip > Spectral Editor. A box, a stroke or a stretch of time over the clip's picture, turned down, up, or healed: what stands out comes down to what is around it. With harmonics if you want them. The recording is never changed, and outside a region every sample is its own | Self-test 235, robot `filemenu` |
| Shared projects | Window > Shared Project. The stems of one song from several people, in a private GitHub repository of yours. Each stem carries who made it, what they did and which version it follows, checked against the account GitHub names for it. Listen, bring in, deliver, choose the version in use | Self-test 234, robot `filemenu` (against a stand-in for GitHub on the same machine) |

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| A track that plays into a bus or a group was silent by itself | Its stem, its commit, its clips exported or consolidated, and its measurement by the Assistant came out empty, because the engine left out a track whose destination was not in the render (engine patch 0041) | Self-test 238, robot `filemenu` |
| A bus's or a group's stem was silent | It was rendered without the tracks that go into it. A stem is now what comes out of its track, with what plays, sends or keys into it | Self-test 238 |
| An audio clip on an instrument's track was silent | The instrument wrote over it. An instrument that takes no audio is now heard beside it, in time with it. One that takes audio still gets it (engine patch 0042) | Self-test 238 |
| A new bus could wake old sends | Delete a bus, and tracks kept their sends to its number. The next bus made took that number and heard them. A new bus now takes a number that nothing points to | Self-test 238 |
| A send kept its bus's old name | Rename a bus, and the mixer's sends went on showing the name it was made with | Robot `filemenu` |
| One busy moment silenced sound that was in time | While its load was over 98 %, the engine cut whole blocks out in mid-wave: a click, or several, after a single slow block. It no longer leaves any out | Self-test 236 |
| An edit while playing could leave one block of sound out | After most edits the session is built again and handed to the sound card's thread. The engine locked that thread out for a moment as it did so, and a block that came just then was silent: a click, seldom, and more often on a busy machine | Self-test 236; engine patch 0044 |
| One Undo did not always take a whole plan of the Assistant's back | A plan with something slow in it came apart after a third of a second, and one Undo took its last changes only. Closing the window in the middle of a plan ends its step too | Self-tests 211, 217 |
| The example extension dated an evening's mix tomorrow | It used the date in Greenwich | Self-test 102 |

## What leaves the Mac

Shared projects are the only new use of the network. Nothing is sent before **Deliver**, and then only the stems you chose, with your name, the words you typed, their loudness and a fingerprint of the tempo map. The session is never sent. The token stays in the keychain. In Unplugged, all of it is closed.

## Deferred

| Item | Why |
| --- | --- |
| A try with a real private repository | It needs your account. The stand-in answers as GitHub's documentation says it does |
| Spectral editing of a warped or reversed clip | The picture and the clip would not lie in the same time. The window says what to undo first |
| Attracting a stroke to the partial under it | Later, with pitch editing |
| Notes, requests and approvals in a shared project | Not begun |

## Licences

No new dependency. FLAC is JUCE's own copy (BSD). GitHub's REST API is used as documented, over HTTPS.
