# Tonkori LLM, stage 4: it acts, it sits an exam, it can be replaced

In Local, Tonkori LLM can now change the session, always with a plan first. An exam on your own Mac says what each model can be trusted with. A newer model can take an old one's place, and give it back.

## Try it

1. Open a session, then **Window > Assistant** in **Local**, and ask: *Bring the lead vocal down 3 dB and mute the click.* Read the plan, click **Apply**, then Command-Z once: both are back.
2. Ask it to delete something. It asks, and does nothing until you say so.
3. **Help > Tonkori LLM > Run the Exam…** Choose **Tonkori LLM, Quick** and click **Start**. It says how long is left once it has answered a few. Stop it when you like: it goes on from there. Let it run overnight.
4. Do the same for **Tonkori LLM, Deep**. It is several times slower.
5. The two reports are in the drive's folder `exam`, as text. **These are the two that this stage waits for.**
6. On the page **By ear**, pick between the two models' answers to twelve questions. Their names come at the end.
7. **Settings > AI > Upgrades:** what the exam said, how it has grown, and **Look now**.

## Built

- **Local changes the session.** The setting is Settings > AI > Models, "Tonkori LLM may change the session", and it is on. A plan first always, which cannot be turned off for a model on this Mac. A removal always asks. Each approved plan is one Undo. With the setting off, the model is not even told of the tools that change.
- **Calls held to their tools.** A value that a tool does not take is handed back to the model once, with the tool's own words. A second miss ends the exchange in plain words, and nothing is changed. Eight steps at most in one exchange.
- **A fast first answer.** What stands at the beginning of every request, the instructions and the tools, is read once per model and kept on the Mac's own disk. After loading it is given back instead of read again. A changed prompt or tool makes the kept one useless, and it is made anew.
- **The exam** (`docs/EXAM.md`): 49 tasks at the desk in sessions made for it, 135 questions and three more on the world with the library and without it, and twelve for your ear. Marked by a program. The report has the score for each kind, words a second, the time to the first word, the memory, and every answer that was not right.
- **What the exam leads to.** A model below the marks of one half is not offered for that half. Settings > AI > Upgrades says so, and has **Use it anyway**. The marks are proposals until your two reports are here.
- **Add to my exam**, under **That's wrong…**: write what a right answer has to hold, and every later model is asked your question.
- **Upgrades.** A list of the models that were tried is published with every release. It is looked for once a month, or with **Look now**. With Unplugged on it is never looked for by itself, and **Look now** lets that one request out. Nothing about you is sent. On a Mac that is never online: **I have the list…**
- **A newer model goes beside the old one**, sits the same exam, and is compared with it question by question: better only when it is more than luck, it makes up no more, and it asked every time it must. You put it in its place. **Go Back** returns to the one before. A file goes only when you remove it. The notebook, the library and your own questions are not touched.
- **The user's manual** has a chapter on all of this, which is also on Tonkori's own shelf.

## Fixed

- The real Quick sat the 49 tasks at the desk before you do. It got 75 % of the facts and 67 % of the changes, and most of what it got wrong had one cause: asked for "the lead vocal", it took track 1
  without looking. The session's tracks and markers now come with every question that may be about the session, read by Tonkori itself. On
  its second sitting it did all 49. That figure flatters it: the fault was found with these same tasks. Your own sessions are the test that counts.
- The Mac fell asleep over a night's exam or download if its own settings let it. While a model sits the exam, and while a shelf or a model comes, Tonkori keeps it awake; the screen may go dark.
- The exam marked "I don't see a harmonica track in the session" as wrong. That is the right answer.
- The small search model's program went on using the folder it had when Tonkori was opened, after another was chosen.

## Not as the plan has it

- This stage's exam and upgrades share self-test group 218, since group 169 came into main with another pull request while this one was open. The library's group is 219 for the same reason: 207 to 209 are taken.
- A newer search model is not offered by the list: it would make every passage's figures useless. It comes with a Tonkori that makes them anew.

## Deferred

- The music desk, and your own sessions as something to ask about: stage 5, after your two reports.

## Licences

No new part was added. The exam's questions were written for this project; each names the page or the manual that its answer is in, and a question on a program is asked only when your copy of its manual has the answer, and none is from a book's or a site's own test.
