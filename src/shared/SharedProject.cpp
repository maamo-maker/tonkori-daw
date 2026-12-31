#include "SharedProject.h"
#include "../net/Fetch.h"
#include "../net/Sha256.h"
#include "../engine/Loudness.h"

#if JUCE_MAC
namespace tonkori::platform { bool keychainSaveFor (const char* account, const std::string&); std::string keychainLoadFor (const char* account); }
#endif

namespace te = tracktion;

namespace tonkori::shared
{
    namespace
    {
        const juce::String api ("https://api.github.com"), uploads ("https://uploads.github.com");
        const juce::String projectPath ("tonkori/project.json"), peoplePath ("tonkori/people/");
        constexpr juce::int64 largestAsset = (juce::int64) 2 * 1024 * 1024 * 1024 - 1;

        juce::var object (std::initializer_list<std::pair<const char*, juce::var>> p)
        {
            auto* o = new juce::DynamicObject();
            for (auto& [k, v] : p) o->setProperty (k, v);
            return juce::var (o);
        }

        /** An account's or a repository's name, as GitHub allows them. */
        bool isName (const juce::String& s)
        {
            return s.isNotEmpty() && s.length() <= 100 && s != "." && s != ".."
                   && s.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.");
        }
        bool isId (const juce::String& s)          { return s.length() == 64 && s.containsOnly ("0123456789abcdef"); }
        juce::String line (const juce::var& v, int longest = 200)
        {
            return v.toString().replaceCharacters ("\r\n\t", "   ").trim().substring (0, longest);
        }

        juce::String sha256Of (const juce::File& f)
        {
            juce::FileInputStream in (f);
            if (in.failedToOpen()) return {};
            Sha256 h;
            juce::HeapBlock<char> b (1 << 20);
            for (;;) { const int n = in.read (b, 1 << 20); if (n <= 0) break; h.add (b, (size_t) n); }
            return h.finish();
        }
    }

    //==============================================================================
    std::vector<juce::String> Project::parts() const
    {
        std::vector<juce::String> v;
        for (auto& s : stems) if (std::find (v.begin(), v.end(), s.part) == v.end()) v.push_back (s.part);
        return v;
    }
    std::vector<const Stem*> Project::versions (const juce::String& part) const
    {
        std::vector<const Stem*> v;
        for (auto& s : stems) if (s.part == part) v.push_back (&s);
        return v;
    }
    const Stem* Project::find (const juce::String& id) const
    {
        for (auto& s : stems) if (s.id == id) return &s;
        return nullptr;
    }
    int Project::versionOf (const Stem& stem) const
    {
        int n = 0;
        for (auto& s : stems) if (s.part == stem.part) { ++n; if (s.id == stem.id) return n; }
        return n;
    }
    bool Project::undecided (const juce::String& part) const
    {
        if (chosen.count (part) > 0) return false;
        int newest = 0;
        for (auto* s : versions (part))
        {
            bool followed = false;
            for (auto* o : versions (part)) followed = followed || o->replaces == s->id;
            if (! followed) ++newest;
        }
        return newest > 1;
    }
    const Stem* Project::current (const juce::String& part) const
    {
        if (const auto it = chosen.find (part); it != chosen.end())
            if (auto* s = find (it->second); s != nullptr && s->part == part) return s;
        const Stem* best = nullptr;
        for (auto* s : versions (part))
        {
            bool followed = false;
            for (auto* o : versions (part)) followed = followed || o->replaces == s->id;
            if (! followed) best = s;
        }
        return best;
    }

    std::vector<const Word*> Project::said (const juce::String& stemId) const
    {
        std::vector<const Word*> v;
        for (auto& w : words) if (w.stem == stemId && (w.kind == Word::Kind::note || w.kind == Word::Kind::request)) v.push_back (&w);
        return v;
    }
    const Word* Project::findWord (const juce::String& id) const
    {
        for (auto& w : words) if (w.id == id) return &w;
        return nullptr;
    }
    const Word* Project::doneBy (const Word& request) const
    {
        for (auto& w : words) if (w.kind == Word::Kind::done && w.answers == request.id && w.verified()) return &w;
        return nullptr;
    }
    std::vector<const Word*> Project::openRequests (const juce::String& part) const
    {
        std::vector<const Word*> v;
        for (auto& w : words)
            if (w.kind == Word::Kind::request)
                if (const auto* s = find (w.stem); s != nullptr && s->part == part && doneBy (w) == nullptr) v.push_back (&w);
        return v;
    }
    bool Project::approves (const juce::String& account, const juce::String& stemId) const
    {
        const auto* s = find (stemId);
        if (s == nullptr || s->by.equalsIgnoreCase (account)) return false;
        bool yes = false;
        for (auto& w : words)
            if (w.stem == stemId && w.verified() && w.by.equalsIgnoreCase (account))
            {
                if (w.kind == Word::Kind::approval) yes = true;
                if (w.kind == Word::Kind::withdrawn) yes = false;
            }
        return yes;
    }
    juce::StringArray Project::approvedBy (const juce::String& stemId) const
    {
        juce::StringArray names, asked;
        for (auto& w : words)
            if (w.stem == stemId && w.kind == Word::Kind::approval && ! asked.contains (w.by, true))
            {
                asked.add (w.by);
                if (approves (w.by, stemId)) names.add (w.byName.isNotEmpty() ? w.byName : w.by);
            }
        return names;
    }

    //==============================================================================
    namespace
    {
        const char* const wordKinds[] = { "note", "request", "done", "approval", "withdrawn" };
        bool isWordId (const juce::String& s) { return s.isNotEmpty() && s.length() <= 40 && s.containsOnly ("0123456789abcdef-"); }
    }

    juce::var toJson (const Word& w)
    {
        return object ({ { "tonkoriWord", 1 }, { "id", w.id }, { "kind", wordKinds[(int) w.kind] }, { "stem", w.stem }, { "answers", w.answers }, { "by", w.by }, { "name", w.byName },
                         { "at", w.at.toISO8601 (true) }, { "seconds", w.seconds }, { "text", w.text } });
    }

    std::optional<Word> wordFromJson (const juce::var& d)
    {
        if ((int) d["tonkoriWord"] != 1 || ! isName (d["by"].toString()) || ! isWordId (d["id"].toString()) || ! isId (d["stem"].toString())) return {};
        Word w;
        int kind = -1;
        for (int i = 0; i < 5; ++i) if (d["kind"].toString() == wordKinds[i]) kind = i;
        if (kind < 0) return {};                                   // (a kind of a newer version)
        w.kind = (Word::Kind) kind;
        w.id = d["id"].toString(); w.stem = d["stem"].toString();
        w.answers = isWordId (d["answers"].toString()) ? d["answers"].toString() : juce::String();
        w.by = d["by"].toString(); w.byName = line (d["name"], 80);
        w.text = line (d["text"], 2000);
        w.at = juce::Time::fromISO8601 (d["at"].toString());
        const double s = (double) d["seconds"];
        w.seconds = std::isfinite (s) && s >= 0.0 && s < 360000.0 ? s : -1.0;
        if ((w.kind == Word::Kind::note || w.kind == Word::Kind::request) && w.text.isEmpty()) return {};
        if (w.kind == Word::Kind::done && w.answers.isEmpty()) return {};
        return w;
    }

    //==============================================================================
    juce::var toJson (const std::vector<Stem>& stems, const Person& by, const juce::String& id, const juce::String& note, juce::Time at)
    {
        juce::Array<juce::var> list;
        for (auto& s : stems)
            list.add (object ({ { "id", s.id }, { "part", s.part }, { "replaces", s.replaces }, { "role", s.role }, { "note", s.note }, { "file", s.file }, { "asset", s.asset },
                                { "bytes", s.bytes }, { "rate", s.rate }, { "bits", s.bits }, { "channels", s.channels }, { "start", s.start }, { "length", s.length },
                                { "lufs", s.lufs }, { "peak", s.peak }, { "tempo", s.tempo } }));
        return object ({ { "tonkoriDelivery", 1 }, { "id", id }, { "by", by.account }, { "name", by.name }, { "at", at.toISO8601 (true) }, { "note", note }, { "stems", list } });
    }

    std::vector<Stem> fromJson (const juce::var& d)
    {
        std::vector<Stem> v;
        if ((int) d["tonkoriDelivery"] != 1 || ! isName (d["by"].toString())) return v;
        auto* list = d["stems"].getArray();
        if (list == nullptr) return v;
        for (auto& s : *list)
        {
            Stem t;
            t.id = s["id"].toString();
            t.part = line (s["part"], 80);
            t.replaces = isId (s["replaces"].toString()) ? s["replaces"].toString() : juce::String();
            t.by = d["by"].toString(); t.byName = line (d["name"], 80);
            t.role = line (s["role"]); t.note = line (s["note"], 1000);
            if (t.note.isEmpty()) t.note = line (d["note"], 1000);
            t.at = juce::Time::fromISO8601 (d["at"].toString());
            t.file = juce::File::createLegalFileName (line (s["file"]));
            t.asset = (juce::int64) s["asset"]; t.bytes = (juce::int64) s["bytes"];
            t.rate = (double) s["rate"]; t.bits = (int) s["bits"]; t.channels = (int) s["channels"];
            t.start = (juce::int64) s["start"]; t.length = (juce::int64) s["length"];
            t.lufs = (double) s["lufs"]; t.peak = (double) s["peak"]; t.tempo = line (s["tempo"], 32);
            if (isId (t.id) && t.part.isNotEmpty() && t.asset > 0 && t.bytes > 0 && t.bytes <= largestAsset
                && t.rate >= 8000.0 && t.rate <= 384000.0 && t.channels > 0 && t.channels <= 64 && t.start >= 0 && t.length > 0)
                v.push_back (t);
        }
        return v;
    }

    //==============================================================================
    juce::String Store::repositoryFrom (const juce::String& typed)
    {
        auto s = typed.trim().fromLastOccurrenceOf ("github.com/", false, true).fromLastOccurrenceOf ("github.com:", false, true);
        while (s.endsWithChar ('/')) s = s.dropLastCharacters (1);
        if (s.endsWithIgnoreCase (".git")) s = s.dropLastCharacters (4);
        const auto p = juce::StringArray::fromTokens (s, "/", {});
        return p.size() >= 2 && isName (p[0]) && isName (p[1]) ? p[0] + "/" + p[1] : juce::String();
    }

    Store::Store (juce::String r, juce::String t, juce::File cache) : repo (repositoryFrom (r)), token (t.trim()), cacheFolder (std::move (cache)) {}

    Store::Reply Store::ask (const juce::String& method, const juce::String& path, const juce::var& body, const juce::String& accept)
    {
        Reply r;
        juce::URL url (path.startsWith ("https://") ? path : api + path);
        if (! body.isVoid()) url = url.withPOSTData (juce::JSON::toString (body, true));
        const juce::String headers = "Authorization: Bearer " + token + "\r\nAccept: " + (accept.isNotEmpty() ? accept : juce::String ("application/vnd.github+json"))
                                     + "\r\nX-GitHub-Api-Version: 2022-11-28\r\nUser-Agent: Tonkori-DAW\r\n" + (body.isVoid() ? "" : "Content-Type: application/json\r\n");
        auto in = net::open (net::What::shared, url, juce::URL::InputStreamOptions (body.isVoid() ? juce::URL::ParameterHandling::inAddress : juce::URL::ParameterHandling::inPostData)
                                                        .withConnectionTimeoutMs (30000).withNumRedirectsToFollow (0).withHttpRequestCmd (method)
                                                        .withStatusCode (&r.status).withResponseHeaders (&r.headers).withExtraHeaders (headers), r.problem);
        if (r.problem.isNotEmpty()) return r;
        if (in == nullptr) { r.problem = "GitHub did not answer. Is this Mac online?"; return r; }
        juce::MemoryOutputStream m;
        m.writeFromInputStream (*in, 64 * 1024 * 1024);
        r.text = m.toUTF8();
        r.json = juce::JSON::parse (r.text);
        return r;
    }

    juce::String Store::wrong (const Reply& r, const juce::String& doing) const
    {
        if (r.problem.isNotEmpty()) return r.problem;
        const auto said = line (r.json["message"], 300);
        if (r.status == 401) return "GitHub does not know this token. It may have ended: make a new one.";
        if (r.status == 403 && said.containsIgnoreCase ("rate limit")) return "GitHub asks for a pause: too many requests in the last hour. Try again later.";
        if (r.status == 403) return "This token may not do that (" + doing + "). It needs to read and write the repository's contents.";
        if (r.status == 404) return "There is no " + repo + ", or this token may not see it.";
        return "GitHub would not " + doing + " (" + juce::String (r.status) + (said.isNotEmpty() ? ": " + said : juce::String()) + ").";
    }

    juce::String Store::connect()
    {
        if (repo.isEmpty()) return "Type the repository as owner/name, or paste its address.";
        if (token.isEmpty()) return "It needs a token, so that GitHub knows who you are.";
        auto who = ask ("GET", "/user");
        if (who.status != 200) return wrong (who, "say who this is");
        self.account = who.json["login"].toString();
        self.name = line (who.json["name"], 80);
        if (self.name.isEmpty()) self.name = self.account;
        if (! isName (self.account)) return "GitHub did not say who this token belongs to.";
        auto about = ask ("GET", "/repos/" + repo);
        if (about.status != 200) return wrong (about, "open the repository");
        if (! (bool) about.json["private"]) return repo + " is public: anyone could hear what is put there. Use a private one.";
        if (about.json["permissions"].isObject() && ! (bool) about.json["permissions"]["push"]) return "This account may read " + repo + " but not write to it. Its owner can change that.";
        if (const auto b = about.json["default_branch"].toString(); isName (b)) branch = b;
        project.owner = about.json["owner"]["login"].toString();
        return refresh();
    }

    juce::String Store::write (const juce::String& path, const juce::String& text, const juce::String& message, bool replace)
    {
        const auto address = "/repos/" + repo + "/contents/" + path;
        for (int go = 0; go < 4; ++go)
        {
            juce::var sha;
            if (replace)
                if (auto there = ask ("GET", address + "?ref=" + branch); there.status == 200) sha = there.json["sha"];
            auto body = object ({ { "message", message }, { "content", juce::Base64::toBase64 (text.toRawUTF8(), text.getNumBytesAsUTF8()) }, { "branch", branch } });
            if (sha.isString()) body.getDynamicObject()->setProperty ("sha", sha);
            auto r = ask ("PUT", address, body);
            if (r.status == 200 || r.status == 201) return {};
            // somebody else wrote to the repository in the same moment: look again, and once more
            if (r.status != 409 && ! (r.status == 422 && replace)) return wrong (r, "write to the repository");
            juce::Thread::sleep (go == 0 ? 50 : 700 * go);
        }
        return "Others are writing to the project at this moment. Try again.";
    }

    juce::String Store::start (const juce::String& name)
    {
        if (started) return "There is a project here already.";
        if (! isOwner()) return "Only the owner of " + repo + " can begin a project in it.";
        if (const auto e = write (projectPath, juce::JSON::toString (object ({ { "tonkoriProject", 1 }, { "name", line (name, 120) }, { "chosen", object ({}) } })), "Begin " + line (name, 120), false); e.isNotEmpty()) return e;
        return refresh();
    }

    juce::String Store::refresh()
    {
        auto tree = ask ("GET", "/repos/" + repo + "/git/trees/" + branch + "?recursive=1");
        if (tree.status == 409 || tree.status == 404) { started = false; project.stems.clear(); return {}; }      // nothing in it yet
        if (tree.status != 200) return wrong (tree, "list the project");
        auto* list = tree.json["tree"].getArray();
        if (list == nullptr) return "GitHub's answer could not be read.";
        cacheFolder.createDirectory();
        auto textOf = [this] (const juce::String& blob, juce::String& problem) -> juce::String
        {
            // (a blob never changes: once here, it is not asked for again)
            const auto kept = cacheFolder.getChildFile (blob + ".json");
            if (kept.existsAsFile()) return kept.loadFileAsString();
            auto r = ask ("GET", "/repos/" + repo + "/git/blobs/" + blob);
            if (r.status != 200) { problem = wrong (r, "read the project"); return {}; }
            juce::MemoryOutputStream m;
            juce::Base64::convertFromBase64 (m, r.json["content"].toString().removeCharacters ("\r\n "));
            kept.replaceWithText (m.toUTF8());
            return m.toUTF8();
        };
        auto isBlob = [] (const juce::String& s) { return s.length() >= 40 && s.length() <= 64 && s.containsOnly ("0123456789abcdef"); };
        Project next;
        next.owner = project.owner;
        bool found = false;
        juce::String problem;
        for (auto& e : *list)
        {
            const auto path = e["path"].toString(), blob = e["sha"].toString();
            if (e["type"].toString() != "blob" || ! isBlob (blob) || (juce::int64) e["size"] > 1024 * 1024) continue;
            if (path == projectPath)
            {
                const auto p = juce::JSON::parse (textOf (blob, problem));
                if (problem.isNotEmpty()) return problem;
                if ((int) p["tonkoriProject"] > 1) return "This project was made by a newer Tonkori.";
                found = (int) p["tonkoriProject"] == 1;
                next.name = line (p["name"], 120);
                if (auto* o = p["chosen"].getDynamicObject())
                    for (auto& c : o->getProperties()) if (isId (c.value.toString())) next.chosen[line (c.name.toString(), 80)] = c.value.toString();
            }
            else if (path.startsWith (peoplePath) && path.endsWith (".json"))
            {
                const auto what = juce::JSON::parse (textOf (blob, problem));
                if (problem.isNotEmpty()) return problem;
                auto stems = fromJson (what);
                auto word = wordFromJson (what);
                if (stems.empty() && ! word) continue;
                // who GitHub says put it there: the first commit of the file is its author's (a file is written once)
                auto& author = authors[blob];
                if (author.isEmpty())
                {
                    const auto kept = cacheFolder.getChildFile (blob + ".author");
                    if (kept.existsAsFile()) author = kept.loadFileAsString();
                    else if (auto c = ask ("GET", "/repos/" + repo + "/commits?per_page=1&path=" + juce::URL::addEscapeChars (path, true)); c.status == 200)
                    {
                        author = c.json[0]["author"]["login"].toString();
                        if (author.isNotEmpty()) kept.replaceWithText (author);
                    }
                }
                for (auto& s : stems) { s.committedBy = author; if (next.find (s.id) == nullptr) next.stems.push_back (s); }
                if (word && next.findWord (word->id) == nullptr) { word->committedBy = author; next.words.push_back (*word); }
            }
        }
        std::stable_sort (next.stems.begin(), next.stems.end(), [] (const Stem& a, const Stem& b) { return a.at < b.at; });
        std::stable_sort (next.words.begin(), next.words.end(), [] (const Word& a, const Word& b) { return a.at < b.at; });
        // whatever the clocks say, a version comes after the one it follows
        for (size_t i = 0; i < next.stems.size(); ++i)
            for (size_t k = i + 1; k < next.stems.size(); ++k)
                if (next.stems[i].replaces == next.stems[k].id) { std::rotate (next.stems.begin() + (long) i, next.stems.begin() + (long) k, next.stems.begin() + (long) k + 1); break; }
        project = std::move (next);
        started = found;
        return {};
    }

    juce::String pack (Outgoing& o, const Step& step)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> in (fm.createReaderFor (o.audio));
        if (in == nullptr || in->lengthInSamples <= 0) return o.audio.getFileName() + " could not be read.";
        o.about.rate = in->sampleRate; o.about.channels = (int) in->numChannels; o.about.length = in->lengthInSamples; o.about.bits = (int) in->bitsPerSample;
        const auto loud = loudness::analyse (o.audio, fm, [&] (double p) { return ! step || step ("Measuring " + o.about.part, p); });
        if (! loud.complete) return "cancelled";
        o.about.lufs = std::isfinite (loud.integrated) ? loud.integrated : -200.0;
        o.about.peak = std::isfinite (loud.truePeakDb) ? loud.truePeakDb : -200.0;
        if (! o.audio.hasFileExtension ("wav") || in->numChannels > 8 || in->usesFloatingPointData) return {};
        const auto to = o.audio.withFileExtension ("flac");
        to.deleteFile();
        juce::FlacAudioFormat flac;
        std::unique_ptr<juce::OutputStream> out = to.createOutputStream();
        if (out == nullptr) return to.getFileName() + " could not be written.";
        auto writer = flac.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (in->sampleRate).withNumChannels ((int) in->numChannels)
                                                      .withBitsPerSample (juce::jlimit (16, 24, (int) in->bitsPerSample)).withQualityOptionIndex (5));
        if (writer == nullptr) return to.getFileName() + " could not be written.";
        for (juce::int64 at = 0; at < in->lengthInSamples;)
        {
            const int n = (int) std::min ((juce::int64) 65536 * 4, in->lengthInSamples - at);
            if (! writer->writeFromAudioReader (*in, at, n)) return to.getFileName() + " could not be written: is the disk full?";
            at += n;
            if (step && ! step ("Packing " + o.about.part, (double) at / (double) in->lengthInSamples)) { writer = nullptr; to.deleteFile(); return "cancelled"; }
        }
        writer = nullptr;
        in = nullptr;
        o.audio.deleteFile();
        o.audio = to;
        return {};
    }

    juce::String Store::deliver (std::vector<Outgoing>& out, const juce::String& note, const Step& step)
    {
        if (! started) return "There is no project here yet.";
        if (out.empty()) return "Nothing to deliver.";
        for (auto& o : out)
            if (o.audio.hasFileExtension ("wav"))
                if (const auto wrong = pack (o, step); wrong.isNotEmpty()) return wrong;
        double all = 0, done = 0;
        for (auto& o : out)
        {
            o.about.bytes = o.audio.getSize();
            if (o.about.bytes <= 0) return o.audio.getFileName() + " could not be read.";
            if (o.about.bytes > largestAsset) return o.about.part + " is over 2 GB: GitHub takes no single file as large as that.";
            o.about.id = sha256Of (o.audio);
            if (project.find (o.about.id) != nullptr) return o.about.part + " is in the project already: this very audio.";
            if (const auto* now = project.current (o.about.part)) o.about.replaces = now->id;
            all += (double) o.about.bytes;
        }
        const auto id = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S-") + juce::Uuid().toString().substring (0, 6);
        juce::StringArray names;
        for (auto& o : out) names.add (o.about.part);
        const auto title = names.joinIntoString (", ").substring (0, 120) + ", by " + self.name;
        if (step && ! step ("Opening the delivery", 0.0)) return "cancelled";
        // a draft is seen only by those who may write, and is thrown away if this does not come to its end
        auto release = ask ("POST", "/repos/" + repo + "/releases", object ({ { "tag_name", "tonkori-" + id }, { "target_commitish", branch }, { "name", title }, { "body", note }, { "draft", true } }));
        if (release.status != 201) return wrong (release, "open the delivery");
        const auto releaseId = (juce::int64) release.json["id"];
        const auto address = "/repos/" + repo + "/releases/" + juce::String (releaseId);
        auto giveUp = [&] (const juce::String& why) { ask ("DELETE", address); return why; };
        for (auto& o : out)
        {
            const auto name = juce::File::createLegalFileName (o.about.part).replaceCharacter (' ', '-').retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")
                              + "." + o.about.id.substring (0, 8) + o.audio.getFileExtension().toLowerCase();
            o.about.file = name;
            juce::MemoryBlock data;
            if (! o.audio.loadFileAsData (data)) return giveUp (o.audio.getFileName() + " could not be read.");
            Reply r;
            bool stopped = false;
            const auto url = juce::URL (uploads + address + "/assets?name=" + juce::URL::addEscapeChars (name, true)).withPOSTData (data);
            auto in = net::open (net::What::shared, url, juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData).withConnectionTimeoutMs (60000).withNumRedirectsToFollow (0)
                                     .withHttpRequestCmd ("POST").withStatusCode (&r.status).withResponseHeaders (&r.headers)
                                     .withProgressCallback ([&] (int sent, int) { stopped = step && ! step ("Sending " + o.about.part, (done + sent) / juce::jmax (1.0, all)); return ! stopped; })
                                     .withExtraHeaders ("Authorization: Bearer " + token + "\r\nAccept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\nUser-Agent: Tonkori-DAW\r\nContent-Type: application/octet-stream\r\n"), r.problem);
            if (stopped) return giveUp ("cancelled");
            if (in != nullptr) { r.text = in->readEntireStreamAsString(); r.json = juce::JSON::parse (r.text); }
            if (r.status != 201) return giveUp (in == nullptr && r.problem.isEmpty() ? juce::String ("The line was cut while sending " + o.about.part + ". Nothing was delivered: try again.") : wrong (r, "take " + o.about.part));
            o.about.asset = (juce::int64) r.json["id"];
            done += (double) o.about.bytes;
            if (step && ! step ("Sent " + o.about.part, done / juce::jmax (1.0, all))) return giveUp ("cancelled");
        }
        if (auto r = ask ("PATCH", address, object ({ { "draft", false } })); r.status != 200) return giveUp (wrong (r, "finish the delivery"));
        std::vector<Stem> stems;
        for (auto& o : out) stems.push_back (o.about);
        const auto file = peoplePath + self.account + "/" + id + ".json";
        if (const auto e = write (file, juce::JSON::toString (toJson (stems, self, id, note, juce::Time::getCurrentTime())), title, false); e.isNotEmpty()) return giveUp (e);
        return refresh();
    }

    juce::String Store::fetch (const Stem& s, const juce::File& to, const Step& step)
    {
        if (to.existsAsFile() && to.getSize() == s.bytes && sha256Of (to) == s.id) return {};
        to.getParentDirectory().createDirectory();
        // GitHub answers with where the file is, for some minutes; that place is not told who asks (it refuses if it is)
        auto r = ask ("GET", "/repos/" + repo + "/releases/assets/" + juce::String (s.asset), {}, "application/octet-stream");
        juce::String place;
        for (auto& k : r.headers.getAllKeys()) if (k.equalsIgnoreCase ("Location")) place = r.headers[k];
        if (r.status < 300 || r.status >= 400 || ! place.startsWith ("https://"))
            return r.status == 404 ? s.part + " is no longer there: its delivery was taken back." : wrong (r, "hand over " + s.part);
        net::Wanted w;
        w.what = net::What::shared;
        w.addresses.add (place);
        w.to = to;
        w.bytes = s.bytes;
        w.sha256 = s.id;
        return net::fetch (w, [&] (const net::Progress& p) { return ! step || step ("Fetching " + s.part, p.total > 0 ? (double) p.done / (double) p.total : 0.0); });
    }

    juce::String Store::choose (const juce::String& part, const juce::String& id)
    {
        if (! isOwner()) return "Only " + project.owner + " chooses the versions in use.";
        const auto* s = project.find (id);
        if (s == nullptr || s->part != part) return "That version is not in the project.";
        if (const auto e = refresh(); e.isNotEmpty()) return e;                     // (chosen by the owner on another machine, perhaps)
        auto* chosen = new juce::DynamicObject();
        const juce::var c (chosen);
        for (auto& [p, i] : project.chosen) chosen->setProperty (p, i);
        chosen->setProperty (part, id);
        if (const auto e = write (projectPath, juce::JSON::toString (object ({ { "tonkoriProject", 1 }, { "name", project.name }, { "chosen", c } })), "Use another version of " + part, true); e.isNotEmpty()) return e;
        return refresh();
    }

    juce::String Store::say (Word w)
    {
        if (! started) return "There is no project here yet.";
        const auto* s = project.find (w.stem);
        if (s == nullptr) return "That version is not in the project.";
        w.text = line (w.text, 2000);
        if ((w.kind == Word::Kind::note || w.kind == Word::Kind::request) && w.text.isEmpty()) return "Type what you want to say first.";
        if (w.kind == Word::Kind::approval && s->by.equalsIgnoreCase (self.account)) return "This one is yours: the others approve it.";
        if (w.kind == Word::Kind::done)
        {
            const auto* asked = project.findWord (w.answers);
            if (asked == nullptr || asked->kind != Word::Kind::request) return "That request is not in the project.";
            if (project.doneBy (*asked) != nullptr) return {};
        }
        w.by = self.account; w.byName = self.name;
        w.at = juce::Time::getCurrentTime();
        w.id = w.at.formatted ("%Y%m%d-%H%M%S-") + juce::Uuid().toString().substring (0, 8);
        static const char* const did[] = { "A note on ", "A request about ", "Done: ", "Approves ", "No longer approves " };
        if (const auto e = write (peoplePath + self.account + "/word-" + w.id + ".json", juce::JSON::toString (toJson (w)), did[(int) w.kind] + s->part + ", by " + self.name, false); e.isNotEmpty()) return e;
        return refresh();
    }

    //==============================================================================
    juce::String tempoMark (te::Edit& e)
    {
        juce::String t;
        for (auto* s : e.tempoSequence.getTempos()) t << juce::String (s->getStartBeat().inBeats(), 6) << ":" << juce::String (s->getBpm(), 6) << ":" << juce::String (s->getCurve(), 4) << ";";
        for (auto* s : e.tempoSequence.getTimeSigs()) t << juce::String (s->getStartBeat().inBeats(), 6) << "=" << s->numerator.get() << "/" << s->denominator.get() << ";";
        Sha256 h;
        h.add (t.toRawUTF8(), t.getNumBytesAsUTF8());
        return h.finish().substring (0, 12);
    }

    namespace { std::atomic<bool> held { false }; juce::String heldToken; }
    void holdTokens (bool on) { held = on; heldToken = {}; }

    void keepToken (const juce::String& t)
    {
       #if JUCE_MAC
        if (! held) { platform::keychainSaveFor ("github-token", t.trim().toStdString()); return; }
       #endif
        heldToken = t.trim();
    }
    juce::String keptToken()
    {
       #if JUCE_MAC
        if (! held) return juce::String (platform::keychainLoadFor ("github-token"));
       #endif
        return heldToken;
    }
}
