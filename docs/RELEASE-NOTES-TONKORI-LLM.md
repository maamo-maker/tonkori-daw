# Tonkori LLM, stage 1: the Assistant's own model answers in Local

Tonkori LLM is a language model that runs on your Mac, inside Tonkori, without the internet. This is the first of its
stages (`docs/PLAN-TONKORI-LLM.md`): it answers. It does not yet look things up (stage 3), so every general answer is
marked, and it does not yet change the session (stage 4).

## Try it

1. Open Settings (Command comma) and choose the **AI** tab. Click **Folder…** and choose the drive with the model files. Opened from
   that drive, Tonkori finds them itself.
2. Open **Window > Assistant** and choose **Local**.
3. Ask anything. The first time, every byte of the model's file is checked while it loads: about a minute for Quick from
   a spinning drive. After that Tonkori keeps a copy on the Mac's own disk, and Quick loads in seconds.
4. Open a session and ask about it: "how loud is track 3?"
5. **Help > Tonkori LLM > Check This Mac…**, then **Check**. It writes a short report into the drive's `exam` folder. That
   report is the first proof on macOS 13.7.1, which the build machine cannot give.

## Built

- **The helper.** The engine runs in a program of its own inside the app (`Contents/Helpers/Tonkori LLM`), with a private
  socket file and no network port: asked for a network address, it does not start. It has no way to download anything. If
  it crashes or goes silent for 30 seconds in the middle of an answer, the Assistant says so and the session plays on;
  the next question starts it again. Quitting Tonkori stops it, and so does Tonkori crashing.
- **Answers in Local**, typed or spoken, on any subject, in the language of the question, with or without a session
  open. It reads the session with the Assistant's nine reading tools only when the question is about the session, and is
  not handed the tools that change it. An answer that did not come from the session carries "from memory, not checked".
- **Its conversation is its own.** Nothing said in Local is in what Claude is sent later. It is kept beside the session in
  `Song.assistant-local.json`.
- **Settings > AI:** the folder; each model's state; "I have the file…", which keeps a file only if its SHA-256 is the
  expected one; "Keep a copy on this Mac" (on for Quick, off for Deep), never made if it would leave under 20 GB free.
- **Memory:** a model that does not fit beside the open session is refused, with the two numbers. It is unloaded after ten
  idle minutes, when the Assistant is turned Off, and when the session needs the memory.
- **The session comes first.** The helper runs behind everything else on half the fast cores. A question asked while
  recording waits for the take. A model is never read from the drive the session plays from, or from the drive Tonkori
  itself runs from, while the session plays: loading waits, and says so.
- **Check This Mac**, and **Help > Licences**: every part of Tonkori that others made, and the weights behind each model.
- **The benchmark** plays the stress session a second time with Tonkori LLM answering, when a model is there: late audio blocks beside the
  figure without it.

## Deferred

- Looking facts up, the library, the manuals and the notebook: stage 3. Until then a general answer is only as good as the
  model's memory, and models this size make things up. Do not rely on a date, a name or a menu command it gives.
- Changing the session: stage 4. In Local it says how you can do it by hand.
- The Unplugged switch, and downloading inside Tonkori: stage 2. The model files are downloaded in the browser for now.

## Licences

- The engine: [llama.cpp](https://github.com/ggml-org/llama.cpp) at its tag b13642, MIT.
- The models (not in the app; you download them): Apache-2.0. Each is named under Help > Licences.
