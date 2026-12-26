# What's new: Claude's answers, followed and trusted (Phase 1)

Branch 1, item 9. The plan is `docs/PLAN-CLAUDE-IN-DAW.md` (pull request #59). The owner's order (14 Dec): Phase 2 first
(pull request #63, which this builds on), then Phase 1 with the US$5 daily cap, then Phase 3 (conversations kept with the
session), then Phase 4 (voice beside typing).

Everything here is in Window > Assistant.

## Built

| Item | Status | Tested by |
|---|---|---|
| Streaming | **Built**: Claude's words appear as they are written. Stop ends an answer mid-sentence, and the conversation is left as it was before the question. A tool's input is put together from the pieces it arrives in, and the answer is kept exactly as it was sent | Group 211, written first: a streamed answer cut into 7-byte pieces (some inside a two-byte letter), its words shown in order and kept whole; Stop after about 700 bytes; a stream that ends mid-answer is an error and keeps nothing; an answer that comes whole is read as before |
| Waiting when Claude is busy | **Built**: on 429 (rate limit) or 529 (overloaded), and on a stream that says "overloaded" before any word, the Assistant waits as long as the answer asks, or 2, 4 and then 8 s, and tries again, three times at most. The window says "Claude is busy; trying again in 3 s." Stop is heard while waiting | Group 211: a 529, then a 429 asking for 3 s, then the answer; four 429s give the error and keep nothing; an overloaded stream is tried again |
| Prompt caching | **Built**: the tools, the system prompt and the conversation so far are marked for the API's cache. Each step of a run of tools reads them back at a twentieth of the price of sending them again (on Opus 5.5). "What was sent" shows how many tokens were read from the cache and written to it | Group 211: the marks are where the API documents them (the last tool, the system prompt, the last block of the conversation; a first question stays plain text); the log line |
| One Undo per plan | **Built**: the changes of a plan you approve together are one Undo step ("Assistant: 3 changes") | Group 211: an approved plan of three changes is begun and ended once around all three; in a session, three faders set by one plan come back with one Undo |
| The cost, and the daily cap | **Built**: a line under the conversation shows its tokens in (and how many came from the cache), out, and its price, then the day's spend against the cap. Each answer is priced from the tokens it reports, at the Claude API's published prices (read 15 Dec 2026: Opus 5.5 US$4 in and US$20 out a million, cache writes US$5, reads US$0.20; Sonnet 5.5, Haiku 5.5 and Fable 5.2 likewise; a model not in the table is priced as the dearest). Once the day's spend reaches the cap (**US$5**, the owner's choice; set beside the model, 0 for none), Claude is not asked again until the next day, and the window says why | Group 211: the prices of each model, Haiku's higher prices above 100,000 tokens in, the day's spend adding up and starting again the next day, the cap kept with the settings, an answer's tokens and price reported, no request at the cap |

## Deferred

| Item | Why |
|---|---|
| The cap in a Settings window | Tonkori's AI settings (the mode, the key, the model, Ask before changes) are all in the Assistant window, so the cap is there too, beside the model |
| Prices that change | The table is in `src/ai/AiCore.h` (`priceOf`), with the date it was read; it is to be updated when the published prices change |
| Phases 3 and 4 | Next, in the owner's order |

## Licences

No new dependency and no engine patch.
