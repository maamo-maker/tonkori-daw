# Shared projects

Several people, one song, each in their own studio. A shared project holds the **stems** of the song: finished audio, each with the name of who made it, what they did, and which version it replaces. Sessions stay where they are.

The project lives in a private repository on GitHub that belongs to one of you. Each person has their own free account there. Tonkori needs nothing else, and there is no server of ours in between.

<figure class="wide" data-shot="win-shared"><figcaption>Three parts, by two people.</figcaption></figure>

## Begin a project

1. On GitHub, make a new repository. Choose **Private**. Give it a first file, such as a README, when GitHub offers.
2. In the DAW, open {{Window > Shared Project}}. Type the repository as *owner/name*, or paste its address.
3. **Get a Token...** opens GitHub's page for one. A token lets this app read and write that repository in your name. Paste it, and click **Connect**. It is kept in this Mac's keychain, and nowhere else.
4. Click **Begin a Project Here**.

| Your repository | The token to ask for |
|---|---|
| Your own | A fine-grained token for that repository, with **Contents: Read and write** |
| Somebody else's | A classic token with the scope **repo**. GitHub's fine-grained tokens do not reach a repository you were only invited to |

To bring others in, open the repository on GitHub, **Settings > Collaborators**, and invite their accounts. They connect in the same way, with their own token.

## Deliver your stems

1. Select the tracks. Click **Deliver Stems...**.
2. Say what you did, in your own words: *played it*, *programming*, *mixed it*. Add a note if you like.
3. Click **Deliver**.

Each track is rendered with its inserts and its fader, from the start of the session to its end, as 24-bit FLAC. A track is a **part** by its name. Deliver the part again, and it is version 2: the first one stays.

Nothing is sent but by this button. The session itself is never sent.

## Hear and use the others' stems

| Button | What it does |
|---|---|
| Look Again | Asks the project for what is new |
| Listen | Plays the stem by itself, without touching the session |
| Bring In | Puts it on a track of its own, at the start of the song, with its maker's name on the clip. A newer version takes the place of the older one on the same track |
| Every Version | Shows the older versions under each part |
| Use This Version | Makes an older or another version the one in use, for everybody. Only the project's owner can |
| Leave | This session no longer belongs to the project. The project does not change |

The line under the list says who made the chosen stem, what they did, and what they wrote. If a stem was made to another tempo map than this session's, it says so.

## Say what you think

Choose a stem. Under the list is what people have said about this version. Type in the line below it, then:

| Button | What it does |
|---|---|
| Note | Everyone in the project can read it |
| Ask for It | A request. It stays open, for everyone to see, until somebody has done it. The list says how many wait on each part, and a request about an older version stays in sight until then |
| Done | Says that the chosen request has been done |
| Approve | Everyone sees that you approve this version. **Take Back** undoes it. Nobody approves their own stem |

With **At the cursor** ticked, a note keeps the place in the song where the cursor is. Double-click the note to go there.

Nothing said is changed or removed afterwards, by anyone. An approval counts only when GitHub's own record says it came from that account.

## Who made what

A stem carries the account of the person who delivered it, and GitHub keeps its own record of which account wrote each delivery. Tonkori compares the two. If they do not agree, the name is marked.

A stem is never changed after it is delivered. Its name in the project is a fingerprint of its content, checked each time it arrives, so what you hear is what was sent.

If two people make a new version of the same part at the same time, both are kept and the part is marked. The owner chooses.

> **Caution** Everyone invited to the repository can read all of it, and can download every stem. To take somebody out, remove them under **Settings > Collaborators** on GitHub. What they have already downloaded stays with them.

## Try it

Make a private repository of your own, connect, and deliver one track. Open {{Window > Shared Project}} in a new session, connect to the same project, and bring it in.
