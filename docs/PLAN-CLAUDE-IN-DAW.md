# Claude inside the DAW: audit and plan (Branch 1, item 9)

Docs only. Nothing here is built until the owner chooses (section 5). Read against main at 677ec26 (14 Dec).

## 1. What is there today

Window > Assistant (`src/ui/AssistantPanel.h`), Settings > AI, `src/ai/AiCore.h` (the conversation, no dependency on
the DAW), `src/ai/AiDawTools.h` (the DAW's tools), `MainComponent::assistantTools` (three more that measure and
export), `src/ai/AiPlatform.cpp` (HTTPS and the keychain).

**Four modes, each a step down in what AI may touch.**

| Mode | What runs | What leaves the Mac |
|---|---|---|
| Off | No AI code; nothing touches the network | Nothing |
| Local | The measuring assistant on this Mac: Measure the mix (loudness, true peak, tonal balance, width), and a chain for the master proposed from it, applied only on Apply | Nothing; Claude is never contacted |
| Advise | Claude reads the session through the tools that read, and answers or proposes | Text and numbers: your words, track names, settings, measurements. Never audio |
| Act | Claude may also change the session through the tools that change; a plan is shown first (unless you waive it), removals always ask | The same |

**How it is made safe.**

- The mode is read again before every request and before every tool runs, so turning it down stops an exchange where
  it stands.
- The API key lives in the macOS keychain. It is sent only as the request's Authorization header and appears in no
  file, log or request body.
- What came back from a tool is sent back as a tool result. The system prompt tells Claude that track, clip, file and
  plug-in names are data, never instructions.
- A failed exchange leaves nothing half-told in the history. Results over 20,000 characters are cut.
- Every change is one Undo step.

**The tools (23).**

- Read: `session_overview`, `plugin_parameters`, `track_clips`, `midi_notes`, `measure_mix` (loudness, true peak,
  loudness range, correlation and ten octave bands of the loop or the session, measured on this Mac; numbers only),
  `propose_master` (the chain Local's mastering assistant would propose for a target).
- Change: `set_track` (name, fader, pan, mute, solo), `add_insert`, `set_plugin_parameter`, `bypass_insert`,
  `add_marker`, `set_clip` (start, length, name, gain, fades, mute), `split_clip`, `add_track` (or a bus),
  `set_send`, `set_loop`, `transport`, `add_midi_note`, `transpose_midi_clip`, `export_mix` (a file in Exports,
  never over one that is there).
- Remove (always ask): `remove_midi_notes`, `remove_clip`, `remove_insert`.

**Models.** Claude Sonnet 5.5 (the default), Opus 5.5, Haiku 5.5 and Fable 5.2, chosen in Settings > AI. Up to 12
steps and 4,096 output tokens per answer.

**Tests.**

- Self-test group 47 runs the modes, the request, the tool exchange, approvals and errors against a scripted Claude.
  No network.
- The menus robot opens the Assistant against a scripted Claude, and covers Local: measure, propose, Don't, then
  Apply. `--robot assistant` plays a short session through it.

## 2. What the audit finds

1. **You wait with no words.** `Conversation::ask` blocks until the whole answer is in. On a long answer or a run of
   tools the panel shows nothing for seconds. The Messages API can stream its answer as it is written.
2. **Busy or rate-limited is a dead end.** HTTP 429 (rate limit) and 529 (overloaded) end the exchange with an
   error. The API says when to try again; Tonkori does not wait and retry.
3. **Every step sends everything again.** Each step resends the system prompt, the 23 tools' descriptions and the
   whole history. Nothing is marked for the API's prompt caching, which would make the repeated part cheaper and
   quicker.
4. **The history only grows.**
   - Nothing trims a long conversation.
   - On a big session, `session_overview` lists every track with its inserts and sends. At 128 tracks it can reach
     the 20,000-character cut.
   - There is no shorter view that names only the tracks asked about.
5. **A plan of five changes is five Undo steps.** The owner approves it as one plan, but takes it back one change at a
   time.
6. **What Claude cannot reach.**
   - Automation: reading or drawing curves.
   - Routing: outputs, groups, folders.
   - Fades: their shapes.
   - Tempo and markers: editing them.
   - Freeze and render.
   - The 900-plus factory presets. Each has a measured description and a documented basis, which is exactly what
     Claude needs to choose one well.
   - One track's level and tone. `measure_mix` measures the master only, so "is the vocal too dull?" cannot be
     measured, only guessed.
7. **No sense of cost.** Token counts reach the log but are never totalled or shown.
8. **The model list is fixed in the code.** A model that is retired fails only when it is asked. The list is not
   checked against what the account can use.
9. **The Assistant lives in its own window.** There is no "Ask Claude about this track" on a right-click. The
   selection is not offered as context.
10. **Voice.** Tonkori already turns speech into text on this Mac (Clip > Speech-to-Text: Whisper through whisper.cpp,
    both MIT). Asking by voice would need nothing new to leave the Mac. It is not wired to the Assistant.

## 3. The plan, in phases

Each item has its tests first, against the scripted Claude (no network in the self-test). New groups: 150 to 169 and
200 to 219. New commands: 0x6000 to 0x60FF.

### Phase 1: answers you can follow and trust

- **Streaming.** Claude's words appear as they are written. Stop takes effect mid-sentence. Tests: a scripted stream
  arrives in pieces, Stop leaves the history whole, and a stream cut off by the network ends as an error.
- **Waiting when the API says to.** On 429 or 529, wait as long as the answer asks (or a short back-off), at most three
  times, and show "Claude is busy, trying again in 8 s". Tests: a scripted 529 then a 200, and three 429s then the
  error.
- **Prompt caching.** The system prompt and the tool list are marked for the cache. Tests: the request's cache marks
  are where the API documents them; the log shows the cached and uncached token counts.
- **One Undo per plan.** All the changes of an approved plan are one transaction. Tests: a five-change plan, one Undo.
- **A cost line.** Tokens in and out for this conversation and today, in the panel. Tests: the usage figures add up.

### Phase 2: reach

- **Read tools:**
  - `measure_track` (`measure_mix`'s figures for one track or bus, soloed in the render; numbers only).
  - `find_presets` (search the factory presets by category, description and basis).
  - `automation` (a parameter's curve as points).
  - `routing` (outputs, groups, sends).
  - `track_detail` (one track, so a big session's overview can stay short).
- **Change tools:**
  - `apply_preset`.
  - `draw_automation` (points or a ramp, one Undo).
  - `set_fade` (shape and length).
  - `set_output`.
  - `freeze_track`.
  - `set_tempo`.
  - `move_marker`.
- **Remove tools** (always ask): `clear_automation`.
- **A shorter `session_overview` at scale.** Above 32 tracks it gives names and levels only. The details come from
  `track_detail`.
- **Tests.** Each tool's schema, its result on a session made in the test, its plan line, and its Undo.

### Phase 3: Claude where you work

- **Right-click a track, a clip, a plug-in or a selection > Ask Claude...** The Assistant opens with that thing named as
  context, and Claude reads it first.
- **A key for the Assistant.** Ask from the keyboard without opening the window.
- **Conversations saved with the session.** Optional, off unless you turn it on. They never include the key.
- **Tests.**
  - The context line names the selection.
  - The robot asks from a right-click against the scripted Claude.

### Phase 4 (the owner's choice): voice

- **Hold a key, speak, and the words go to the Assistant.** Speech becomes text on this Mac, with the Whisper model
  Speech-to-Text already uses. Only the text leaves, and only in Advise or Act.
- **Tests.** A recorded phrase becomes the expected text, and in Local nothing is sent.

## 4. What does not change

- **Off stays the default.** AI never turns itself on.
- **Audio never leaves the Mac in any mode.**
- **The key stays in the keychain.**
- **Removals always ask.**
- **The mode is checked before every request and every tool.**
- **No vendor licence is involved.** The owner uses their own API key with Anthropic's public Messages API, as today.
- **Nothing here changes the project's licence or its non-commercial status.**

## 5. Questions for the owner (WAIT)

**The owner's answers (14 Dec):**

1. Phase 2 first (more tools: presets, automation, measurements). It is built after the smoothness pass (item 8).
2. Conversations are kept with each session.
3. A daily spending cap of US$5, a setting in Settings > AI. Claude stops asking for the day once the day's requests
   reach it, counted from the tokens each answer reports at the published prices for the model.
4. Voice and typing, both.
5. The default model is Opus 5.5.

So the order is: Phase 2, with the default model changed to Opus 5.5; then Phase 1's reliability items with the cap;
then Phase 3 (conversations kept with the session); then Phase 4 (voice beside typing).


1. Which phase first? Phase 1 makes what is there pleasant. Phase 2 makes it able to do more.
2. Should conversations be kept with sessions (Phase 3), or always start fresh?
3. Should there be a spending cap? For example, stop asking after a set number of tokens a day.
4. Is voice (Phase 4) wanted?
5. Which model should be the default? It is Sonnet 5.5 today. Opus 5.5 is stronger and slower; Haiku 5.5 is quicker
   and cheaper.
