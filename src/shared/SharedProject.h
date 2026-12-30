#pragma once
// Shared projects with per-stem authorship. The meeting place is a private GitHub repository of the owner's (his choice): nobody
// runs a server, every person has an account of their own there, and it keeps who did what and when.
//
//   What travels is stems: finished audio, each with who made it, what it is for, and what it replaces. The session stays on its
//   machine. A stem is never changed once delivered: a new version is a new stem that names the one it follows.
//
//   In the repository:
//     tonkori/project.json                    the project's name, and which version of each part is in use (written by its owner)
//     tonkori/people/<account>/<id>.json      one for each delivery, and one for each thing said about a stem, written only by the
//                                             person who made it, so two people never write the same file and nothing is merged
//     a release for each delivery             its audio, as FLAC (up to 2 GiB a file; the history of the repository stays small)
//
//   What people say to each other is about a version of a part, and at a place in the song if they like: a note, a request (open
//   until somebody says it is done), an approval (which its author can take back). Nothing said is changed or taken away; what
//   follows from all of it is worked out by each reader.
//
//   Who made a stem is what the delivery says, checked against the account that committed it: a delivery in somebody else's name
//   is shown as such.
//
//   Everything goes through the app's one gate to the network (net/Gate.h), so Unplugged closes it. Nothing is sent but by Deliver.

#include <JuceHeader.h>
#include <optional>

namespace tonkori::shared
{
    struct Person { juce::String account, name; };

    struct Stem
    {
        juce::String id;                    // SHA-256 of the file: names it, and says it arrived whole
        juce::String part;                  // what it is for: "Lead Vocal"
        juce::String replaces;              // the id of the version it follows, if any
        juce::String by, byName;            // the account that made it, and that person's name
        juce::String role;                  // what they did, in their words: "sang it", "programming"
        juce::String note;
        juce::Time at;
        juce::String file;                  // its name in the release
        juce::int64 asset = 0, bytes = 0;
        double rate = 0; int bits = 24, channels = 0;
        juce::int64 start = 0, length = 0;  // in the song, in samples at its rate
        double lufs = -200, peak = -200;
        juce::String tempo;                 // the mark of the tempo map it was made to
        juce::String committedBy;           // the account GitHub names for it; empty: not known yet

        bool verified() const               { return committedBy.isNotEmpty() && committedBy.equalsIgnoreCase (by); }
    };

    /** Something said about a stem. */
    struct Word
    {
        enum class Kind { note, request, done, approval, withdrawn };
        Kind kind = Kind::note;
        juce::String id;                    // the name of its file
        juce::String stem;                  // the version it is about
        juce::String answers;               // the request that is done
        juce::String by, byName, text;
        juce::Time at;
        double seconds = -1.0;              // where in the song; below 0: nowhere in particular
        juce::String committedBy;

        bool verified() const               { return committedBy.isNotEmpty() && committedBy.equalsIgnoreCase (by); }
    };

    struct Project
    {
        juce::String name, owner;
        std::map<juce::String, juce::String> chosen;          // part -> the id in use
        std::vector<Stem> stems;                              // oldest first
        std::vector<Word> words;                              // oldest first

        std::vector<juce::String> parts() const;              // in the order they first came
        std::vector<const Stem*> versions (const juce::String& part) const;
        /** The one in use: the owner's choice, or the newest that nothing follows. */
        const Stem* current (const juce::String& part) const;
        const Stem* find (const juce::String& id) const;
        /** 1 for the first version of its part. */
        int versionOf (const Stem&) const;
        /** Two or more newest versions that follow the same one: the owner has to choose. */
        bool undecided (const juce::String& part) const;

        /** The notes and requests about a version, oldest first. */
        std::vector<const Word*> said (const juce::String& stemId) const;
        const Word* findWord (const juce::String& id) const;
        /** Who said a request is done; nullptr while it is open. */
        const Word* doneBy (const Word& request) const;
        /** The requests nobody has done yet, about any version of a part. */
        std::vector<const Word*> openRequests (const juce::String& part) const;
        /** The names of those who approve this version: each person's last word on it, and never its maker's own. Only what GitHub
            says came from them counts. */
        juce::StringArray approvedBy (const juce::String& stemId) const;
        bool approves (const juce::String& account, const juce::String& stemId) const;
    };

    /** A stem to deliver. */
    struct Outgoing { juce::File audio; Stem about; };

    /** What was said and how far it is, for the window. False from it stops the work. */
    using Step = std::function<bool (const juce::String& doing, double proportion)>;

    /** A rendered WAV made ready to send: FLAC, 24 bits (the same samples in about half the room; a WAV stays one when it has more
        than eight channels), and what is told about it: rate, length, loudness. Empty when it went well. */
    juce::String pack (Outgoing&, const Step&);

    /** The repository, as one person sees it. Everything here waits for the network: never on the message thread. */
    class Store
    {
    public:
        /** `repository` is "owner/name", or its address. */
        Store (juce::String repository, juce::String token, juce::File cache);

        static juce::String repositoryFrom (const juce::String& typed);          // "owner/name", or empty

        /** Who this token is, and whether the repository can be used: there, private, and open to writing. Empty when it can. */
        juce::String connect();
        const Person& me() const            { return self; }
        bool isOwner() const                { return self.account.isNotEmpty() && self.account.equalsIgnoreCase (project.owner); }
        bool hasProject() const             { return started; }

        /** Makes the project in a repository that has none. */
        juce::String start (const juce::String& projectName);
        /** Reads what is new. */
        juce::String refresh();
        const Project& get() const          { return project; }

        /** Sends these, as one delivery. Nobody sees any of it before all of it is there. */
        juce::String deliver (std::vector<Outgoing>&, const juce::String& note, const Step&);
        /** The stem's audio, whole and checked, in this file. */
        juce::String fetch (const Stem&, const juce::File& to, const Step&);
        /** The version in use, from now on, for everyone (its owner's to say). */
        juce::String choose (const juce::String& part, const juce::String& id);
        /** Says something about a stem, to everyone in the project. */
        juce::String say (Word);

        juce::String repository() const     { return repo; }

    private:
        struct Reply { int status = 0; juce::var json; juce::StringPairArray headers; juce::String text; juce::String problem; };
        Reply ask (const juce::String& method, const juce::String& path, const juce::var& body = {}, const juce::String& accept = {});
        juce::String write (const juce::String& path, const juce::String& text, const juce::String& message, bool replace);
        juce::String wrong (const Reply&, const juce::String& doing) const;

        juce::String repo, token, branch { "main" };
        juce::File cacheFolder;
        Person self;
        Project project;
        bool started = false;
        std::map<juce::String, juce::String> authors;         // blob -> the account that committed it
    };

    juce::var toJson (const std::vector<Stem>&, const Person& by, const juce::String& deliveryId, const juce::String& note, juce::Time);
    /** The stems of a delivery's file; nothing when it is not one. What it holds came from somebody else: it is checked, and
        nothing in it is used as a path or an address. */
    std::vector<Stem> fromJson (const juce::var&);
    juce::var toJson (const Word&);
    std::optional<Word> wordFromJson (const juce::var&);

    /** A tempo map in twelve letters: two sessions with the same one have the same tempos and metres. */
    juce::String tempoMark (tracktion::Edit&);

    /** The person's token, in the Mac's keychain. */
    void keepToken (const juce::String&);
    juce::String keptToken();
    /** For the tests and the robot: held in memory instead, and the keychain left alone. */
    void holdTokens (bool);
}
