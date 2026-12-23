# Tonkori LLM, stage 2: Unplugged

One switch, and nothing in Tonkori leaves this Mac. Tonkori LLM goes on answering.

## Try it

1. Open Settings (Command comma), **AI**, and tick **Unplugged**. The status bar says so for as long as it is on, and it stays on the next time you open Tonkori.
2. Open **Window > Assistant**: Advise and Act are greyed, and say why. If you were in one of them, you are now in Local. Ask something.
3. Look at **Help**: the web pages are greyed.
4. Untick Unplugged, and click **Download** beside a model. Stop it, and click Download again: it goes on from where it was.
5. **Help > Tonkori LLM > Check This Mac…** now has a line that says whether the system's sandbox keeps the helper from the network. On macOS 13.7.1 only your Mac can tell.

## Built

- **One gate.** Every connection that leaves the Mac goes through one piece of code (`src/net/Gate`): Claude, the three kinds of model downloads, web pages, Ableton Link, and the interface's mixer control when it is set to a
  mixer on another machine. A test reads the source and fails if a connection is opened anywhere else.
- **The switch.** With it on, the gate lets nothing through. What was open is closed: a download stops, and Ableton Link goes off.
- **The helper cannot reach the network.** It enters the system's sandbox before it loads a model, and the system then refuses it any connection, this Mac included. Its socket file and the
  graphics processor still work. The proof asks from inside, and passes on macOS 26; on macOS 13.7.1 Check This Mac says.
- **Downloads that resume.** Tonkori LLM's models now download inside Tonkori, with the bytes done and the time left. Stopped, cut off or closed in the middle, the next try goes on from the last byte. A file is kept only if its
  SHA-256 is the expected one. The stem model and the speech model come through the same code.

## Fixed

- The audit counted three places that reach out and one that never leaves the Mac. There were two more: Ableton Link speaks to other Macs on the local network, and the interface's mixer control can be set to another machine's
  address. Both now go through the gate.

## What Unplugged does not cover

- Plug-ins from other makers. One that checks its licence online opens its own connection, and Tonkori cannot close it.
- macOS itself, and other programs.

## Deferred

- A second app with the network left out of the program altogether: not built, as the plan's default is one app with a switch.
