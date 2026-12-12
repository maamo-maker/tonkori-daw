# Collaboration: design note (Build 62)

Status: design only. Nothing is built until the owner picks the storage (`docs/SPRINT-TO-62.md`, row 62). This
note sets out where shared projects could live, who a collaborator is, what leaves the machine, what a stem carries
with it, and how conflicts are handled. It ends with the decision the owner has to make.

The project's rules hold throughout:

- Open protocols and open formats only. No vendor licences and no vendor contact.
- Nothing leaves the Mac Studio unless the owner sends it.
- The Claude assistant stays text and numbers only and never receives audio. Collaboration audio never passes through it.
- Every instruction for the user is a menu, window or button step.

## 0. What collaboration means here

- **Who.** The owner and a handful of named people: a co-writer, a mixer, a player recording an overdub at home, a
  label or publisher receiving deliveries. Each person is invited by the owner.
- **What moves.** Stems (rendered audio) and their metadata, plus short notes and requests. The session file stays on
  the owner's machine unless the owner chooses to send it, each time.
- **What this is not.** Not live co-editing of one session by two people at once, and not streaming audio between
  studios. Both are out of scope for Build 62.

## 1. Where shared projects could live

### Sizes first

Audio is what makes the choice matter. Uncompressed PCM at 24 bits:

| Material | Rate | Per minute |
|---|---|---|
| One mono track | 48 kHz | 8.64 MB |
| One mono track | 96 kHz | 17.28 MB |
| A 7.1.4 bed (12 channels) | 48 kHz | 103.7 MB |

So for a four-minute song:

- **A delivery of 8 stereo stems** at 24-bit 48 kHz is about 553 MB.
- **A 7.1.4 bed** is about 415 MB.
- **The 40 mono tracks of a session** at 24-bit 96 kHz are about 2.8 GB.

At a 20 Mbit/s upload, the stems take about 3.7 minutes to send and the 40 tracks about 18 minutes. FLAC is lossless
and typically saves a third to a half on mixed music, less on dense material. Whatever the storage, a stem is
written once and never changed, so every option below moves whole new files, not edits to old ones.

### Option A: a folder synced by the owner's own service

Tonkori reads and writes ordinary files in one folder per project. Keeping that folder the same on everyone's machine
is the sync service's job:

- **Syncthing:** an open protocol, machine to machine, with no server.
- **The Nextcloud desktop app:** syncs to the owner's own Nextcloud.
- **Any other service that shows up as a folder in the Finder.**

- **What Tonkori builds.** The folder layout, the manifests and the checks below. No network code.
- **Large audio.** Syncthing slices each file into blocks of 128 KiB up to 16 MiB, hashes each block with SHA-256,
  and sends only the blocks that differ. For new stems every block is new, so in practice whole files move. Syncthing
  writes into a temporary file and renames it when complete. Other services may show a half-arrived file, or an
  "online-only" placeholder that downloads when it is first read. So Tonkori trusts a stem only once its hash matches
  its manifest.
- **Conflicts.** When a file changes on two machines at once, Syncthing keeps both and renames one to
  `<name>.sync-conflict-<date>-<time>-<device>.<ext>`. The layout in section 5 gives every file one writer, so this
  should not happen. If it does, Tonkori shows the copy and never imports it silently.
- **Access.** Everyone in the folder gets every file: per-file permissions are not possible, and a deletion spreads to
  every copy. Each member needs the disk space for the whole project.
- **Offline.** Fully: everyone works on local copies, and changes move when machines next see each other.
- **Setup for a collaborator.** Install the sync app (Syncthing has its own window in a browser; Nextcloud has a
  desktop app) and accept the shared folder.

### Option B: a git-like content store

A small history of text manifests (who delivered what, the current picks, the member list), kept the way git keeps
history. The audio lives beside it in an object store, each file named by the hash of its contents: Git LFS and
git-annex work this way. The objects can sit in a plain folder, on a WebDAV server or in S3-compatible storage.

- **What Tonkori builds.** The most of the three: a content store, its history and merge of manifests, and the
  transfer of objects. It would embed a git library (libgit2, GPL-2.0 with a linking exception) or write its own
  small store. Nothing needs a terminal: it all happens inside Tonkori's windows.
- **Large audio.** Never in the history itself. Objects are immutable and named by hash, so the same take delivered
  twice is stored once. A member fetches only the stems they need. Transfers resume object by object, and a large
  object can be sent in chunks: git-annex's WebDAV remote, for example, splits large files into chunks and can
  encrypt them.
- **Conflicts.** Two members changing the manifest at once is a merge of two small text files. Git's model handles
  this well, and section 5's rules make most merges automatic.
- **Access.** Whatever the object storage gives (folder permissions, WebDAV accounts, S3 keys). History is complete
  and auditable.
- **Offline.** Yes, with a full local history.
- **Setup for a collaborator.** Nothing beyond Tonkori and the storage's account.

### Option C: a WebDAV server

WebDAV (RFC 4918) is HTTP with folders, properties and locks. The owner runs or rents a server: Nextcloud, a NAS with
WebDAV switched on, or Apache with `mod_dav`. Tonkori talks to it directly. The Finder can also open it
(Go > Connect to Server, with the server's `https://` address).

- **What Tonkori builds.** A WebDAV client (HTTPS uploads, downloads, listings and locks), plus the same layout and
  manifests as Option A.
- **Large audio.** A plain upload sends the whole file in one request, and an interrupted upload starts again from
  the beginning. Resumable, chunked upload is a server-specific extension, not part of WebDAV. Nextcloud has one
  (its "chunked upload v2"); an upload left unfinished for 24 hours is deleted. A Tonkori client would use chunks where
  the server offers them, and whole files elsewhere.
- **Locks.** RFC 4918 defines write locks to prevent lost updates, but a WebDAV server is not required to support
  locking at all. Tonkori could use a lock as a courtesy ("I'm working on this slot") and never rely on it.
- **Access.** Per-person accounts and shares on the server. A collaborator needs only Tonkori, or even just a
  browser to fetch a delivery.
- **Offline.** No: the server is the meeting point. Work done offline waits in Tonkori until it can be sent.
- **Cost to the owner.** A server and its upkeep (HTTPS certificate, backups, storage).

### The three side by side

| | A: synced folder | B: git-like store | C: WebDAV server |
|---|---|---|---|
| Tonkori builds | Least | Most | Middle |
| Interrupted transfer | The service resumes it | Resumes per object or chunk | Restarts, unless the server offers chunks |
| History of deliveries | Manifests only | Full and auditable | Manifests only (server versions vary) |
| Who sees what | Everyone sees everything | Per store | Per account and share |
| Disk on each member | The whole project | Only what they fetch | Only what they fetch |
| Works offline | Yes | Yes | No |
| Server to run | None (Syncthing) or own Nextcloud | Storage only | Yes |

## 2. Identity: who a collaborator is, and how they are invited

**A collaborator** has three things:

- a display name;
- a role: co-writer, mixer, player or label;
- a key pair that Tonkori makes for them the first time they join: Ed25519, RFC 8032.

The public key's fingerprint is their identity in every manifest. Each delivery is signed with it, which shows who
delivered it and that nothing was changed on the way.

The storage's own account (a Syncthing device ID, a WebDAV user name) is access, not identity. Keeping the two apart
means the project can move to other storage without rewriting who did what. Account passwords live in the macOS
Keychain, never in the project.

**Inviting someone.**

1. The owner chooses File > Collaborate > Invite..., then enters the person's name, their role and what they may do:
   deliver stems, receive stems, read notes.
2. Tonkori writes an invitation file (`.tkinvite`). It holds the project's location, the owner's public key, the role,
   an expiry date and a one-time code.
3. The owner sends the file by their own email or messages. Tonkori never sends it.
4. The invitee opens it with File > Collaborate > Accept Invitation.... Tonkori makes their key pair and shows the
   owner's fingerprint, to compare by phone or in person before going on. It then writes their acceptance, with
   their name and public key, into the project.
5. The owner approves them in Window > Collaboration. The member list is signed by the owner, so nobody else can add
   a member.

**Removing someone.** The owner takes them off the member list. Access to the storage is closed at the storage
(the sync app, the server), and Tonkori says where. Their past deliveries stay, still credited to them.

**A lost key.** The member rejoins with a new key, and the owner links the old fingerprint to the new one in the
member list.

**Encryption at rest** is optional. Stems can be encrypted to the members' keys (X25519, RFC 7748, in an open format
such as age). That is worth having when the storage is a rented server the owner doesn't control. It isn't needed
between people's own machines.

## 3. What leaves the machine

**By default, nothing.** Each send is one explicit action. Its window lists every file, its size, the destination
and who will be able to read it, and nothing goes until the owner presses Send.

What can leave:

1. **Stems:** audio printed for the purpose, with File > Collaborate > Deliver Stems....
2. **Their metadata:** the delivery's manifest (section 4).
3. **Notes and requests:** short text, such as "the bridge needs a harmony".
4. **A reference mix:** optional; FLAC, or MP3 for listening on a phone.

What never leaves, unless the owner chooses it in the Deliver window, each time:

- **The session** (`.tki`), its edit history and its undo states. "Include the session" is a tick box that is off
  every time the window opens, with no "always" setting.
- **Plug-in states and presets**, unused takes and playlists, and the rest of the media pool.
- **Comments and notes marked private.**
- **Anything about the owner's machine:** file paths (a manifest names stems by their ID, never by where they sit),
  the machine's name, other projects.
- **The assistant's conversations.** Audio never goes to the assistant in any case.

Inside each file, the Broadcast Wave fields Tonkori writes are limited to what the delivery says: the description,
"Tonkori DAW" and the member's name as originator, the date and time, and the timeline position. Tonkori keeps a
local log of each delivery: what went, when, and to whom.

## 4. Stem metadata

Each stem carries its metadata in two places.

**Inside the file.** A Broadcast Wave file (EBU Tech 3285) carries:

- a `bext` chunk: description, originator, date and time, the timeline position (`TimeReference`, in samples since
  midnight) and a unique material ID;
- an iXML chunk: project, song, slot and take names, read by most DAWs and recorders.

Immersive stems go as BW64 with ADM (`chna` and `axml`), which Tonkori Immersive's phase 7 writes (Build 55). Any DAW can read the
position and names without Tonkori.

**In the delivery's manifest.** One small text file per delivery, signed by whoever delivered it:

| Field | What it holds |
|---|---|
| ID | SHA-256 of the audio, which also checks the file arrived whole |
| Slot | What the stem is for: "Lead vocal", "Drums", "Bed 7.1.4" |
| Version, parent | This stem's version, and the version it replaces |
| Delivered by | The member's name and key fingerprint |
| Delivered at | UTC, ISO 8601 |
| Format | Sample rate, bit depth, channels, and the layout for multichannel (a BS.2051 label such as 4+7+0) |
| Position | Start on the song's timeline, in samples at its rate and as timecode; length |
| Song version | The song's version and a hash of its tempo map and metres, for the conflicts in section 5 |
| Tempo and key | The tempo map and metres (or "free time"), and the key |
| Loudness | Integrated loudness (LUFS) and true peak (dBTP), ITU-R BS.1770 |
| Printed from | The tracks or bus it was printed from, by name only |
| Processing | Dither, sample-rate conversion, anything printed in (a reverb return, say) |
| Credits | Optional, only if filled in: role and share, for the publishing record |
| Notes | Free text from the person delivering |

Every stem of a delivery starts at the same point (the song's start, or the delivery's) and runs the full length. Stems
then line up when dropped into any DAW, with no metadata support at all: the lowest common denominator still works.

## 5. Conflicts

**Nothing is overwritten.** A delivered stem is immutable. A slot ("Lead vocal") has a history of versions, and the
current pick is one line in the project's manifest.

**One writer per file.** Each member writes only into their own outbox in the project. Only the owner writes the
project manifest (current picks, member list, song versions). Two people never write the same file, so the storage
never has to choose between them.

The cases that remain:

1. **Two versions of one slot from the same parent.** Both are kept, and the owner picks. The Collaboration window
   plays them A/B, loudness matched as Window > Reference Strip does.
2. **A stem made for an older version of the song.** The tempo map or the form changed since. The manifest's
   song version shows it: "made for version 3; the song is at version 5". The stem still imports at its timeline
   position, flagged.
3. **A file that hasn't fully arrived, or arrived damaged.** Its hash doesn't match the manifest, so it isn't shown
   until it does. Tonkori asks for it again.
4. **A conflict copy made by the storage** (Option A). Tonkori recognises it by name and shows it beside the original.
   It is never imported silently.
5. **Clocks that disagree.** Order comes from parent links and hashes, never from timestamps.
6. **A delivery withdrawn by its author.** Their outbox gets a withdrawal entry. The audio stays until the owner
   clears it.
7. **Two people changing the same session.** This doesn't happen by design: the session doesn't leave. If the owner
   sends it, the copy is a fork. Its changes come back as stems, or as a returned session the owner opens beside
   theirs (File > Import Tracks from Session... already does this).

## 6. Sources

- Syncthing, Understanding Synchronization (blocks, hashes, temporary files, conflict copies):
  https://docs.syncthing.net/users/syncing
- RFC 4918, HTTP Extensions for WebDAV (locking, lost updates): https://www.rfc-editor.org/rfc/rfc4918
- Nextcloud developer manual, chunked file upload (v2, 24-hour expiry):
  https://docs.nextcloud.com/server/stable/developer_manual/client_apis/WebDAV/chunking.html
- git-annex, WebDAV special remote (chunking, encryption): https://git-annex.branchable.com/special_remotes/webdav
- EBU Tech 3285, Broadcast Wave Format; ITU-R BS.2088 (BW64), BS.2076 (ADM), BS.1770 (loudness), BS.2051 (layouts)
- RFC 8032 (Ed25519), RFC 7748 (X25519)

## 7. The decision the owner must make

**Which storage should Tonkori build for first: A (a synced folder), B (a git-like content store) or C (a WebDAV
server)?**

What each choice sets in motion:

- **A:** the smallest build. Tonkori does files, manifests, signatures and checks; the owner and each collaborator run
  Syncthing or the owner's Nextcloud. Everyone holds the whole project, and anyone in the folder sees everything.
- **B:** the largest build, and the strongest history. Members fetch only what they need. It is the one to choose if
  an auditable record of every delivery matters, as it might for label deliveries and splits.
- **C:** a middle-sized build. Per-person access, collaborators need nothing but Tonkori, and the owner runs or rents
  a server. Large uploads restart on a dropped connection unless the server offers chunks.

A recommendation, for the owner to accept or overrule: **A first**. It is the least to build and needs no server, and
the one-writer-per-file layout keeps it free of conflicts. The same folder tree can later be served over WebDAV, so
moving to C costs a client, not a redesign.

Two smaller choices follow from the first:

- **Encrypt stems at rest?** Yes if the storage is a server you don't control; no between your own machines and your
  collaborators'.
- **Send FLAC or WAV?** FLAC saves upload time. WAV opens anywhere without conversion.

Nothing in Build 62 is built before these are answered.
