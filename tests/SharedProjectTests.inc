// Included by EngineSelfTest.cpp. Shared projects with per-stem authorship (group 234), against a GitHub of the test's own that
// answers as the real one is documented to: tokens and accounts, a private repository, files with their blobs and the account
// that committed each, releases and their files, conflicts, redirects. Nothing leaves this machine.

#include "shared/SharedProject.h"
#include "net/Gate.h"

namespace sharedtest
{
    namespace sh = tonkori::shared;

    struct Hub
    {
        struct File { juce::String text, blob, by; };
        struct Asset { juce::int64 id; juce::String name; juce::MemoryBlock data; juce::int64 release; };
        struct Release { juce::int64 id; juce::String name; bool draft = true; juce::String by; };
        std::map<juce::String, sh::Person> tokens { { "own", { "anna", "Anna" } }, { "ben", { "Ben-B", "Ben" } }, { "eve", { "eve", "Eve" } } };
        std::set<juce::String> mayWrite { "anna", "Ben-B", "eve" };
        std::map<juce::String, File> files;
        std::map<juce::int64, Release> releases;
        std::vector<Asset> assets;
        bool isPrivate = true;
        int conflicts = 0, cutUploads = 0, asked = 0;               // the next so many writes lose a race; uploads that are cut
        juce::int64 next = 100;
        juce::String toldPlace;                                     // the headers sent to where a file is kept
        juce::StringArray log;

        static juce::String blobOf (const juce::String& t) { return juce::SHA256 (t.toUTF8()).toHexString().substring (0, 40); }

        std::unique_ptr<juce::InputStream> open (const juce::URL& url, const juce::URL::InputStreamOptions& o)
        {
            ++asked;
            auto answer = [&] (int status, const juce::var& v) -> std::unique_ptr<juce::InputStream>
            {
                if (auto* s = o.getStatusCode()) *s = status;
                const auto t = v.isVoid() ? juce::String() : juce::JSON::toString (v, true);
                return std::make_unique<juce::MemoryInputStream> (t.toRawUTF8(), t.getNumBytesAsUTF8(), true);
            };
            auto obj = [] (std::initializer_list<std::pair<const char*, juce::var>> p) { auto* d = new juce::DynamicObject(); for (auto& [k, v] : p) d->setProperty (k, v); return juce::var (d); };
            auto no = [&] (int s, const char* m) { return answer (s, obj ({ { "message", m } })); };
            const auto method = o.getHttpRequestCmd().isNotEmpty() ? o.getHttpRequestCmd() : juce::String ("GET");
            const auto domain = url.getDomain(), path = url.getSubPath (false);
            const auto headers = o.getExtraHeaders();
            log.add (method + " " + domain + "/" + path);
            if (domain == "storage.example")
            {
                toldPlace = headers;
                for (auto& a : assets) if (path == "a" + juce::String (a.id)) { if (auto* s = o.getStatusCode()) *s = 200; return std::make_unique<juce::MemoryInputStream> (a.data, true); }
                return no (404, "gone");
            }
            const auto token = headers.fromFirstOccurrenceOf ("Bearer ", false, false).upToFirstOccurrenceOf ("\r\n", false, false);
            if (tokens.count (token) == 0) return no (401, "Bad credentials");
            const auto me = tokens[token];
            if (path == "user") return answer (200, obj ({ { "login", me.account }, { "name", me.name } }));
            if (! path.startsWith ("repos/anna/song")) return no (404, "Not Found");
            const auto rest = path.fromFirstOccurrenceOf ("repos/anna/song", false, false).trimCharactersAtStart ("/");
            const bool may = mayWrite.count (me.account) > 0;
            const auto body = juce::JSON::parse (url.getPostData());
            if (rest.isEmpty()) return answer (200, obj ({ { "private", isPrivate }, { "default_branch", "main" }, { "owner", obj ({ { "login", "anna" } }) }, { "permissions", obj ({ { "push", may } }) } }));
            if (rest == "git/trees/main")
            {
                if (files.empty()) return no (409, "Git Repository is empty.");
                juce::Array<juce::var> t;
                for (auto& [p, f] : files) t.add (obj ({ { "path", p }, { "type", "blob" }, { "sha", f.blob }, { "size", (int) f.text.getNumBytesAsUTF8() } }));
                return answer (200, obj ({ { "tree", t } }));
            }
            if (rest.startsWith ("git/blobs/"))
                for (auto& [p, f] : files) if (rest.endsWith (f.blob)) return answer (200, obj ({ { "content", juce::Base64::toBase64 (f.text.toRawUTF8(), f.text.getNumBytesAsUTF8()) }, { "encoding", "base64" } }));
            if (rest == "commits")
            {
                const auto want = url.getParameterValues()[url.getParameterNames().indexOf ("path")];
                juce::Array<juce::var> c;
                if (files.count (want) > 0) c.add (obj ({ { "author", obj ({ { "login", files[want].by } }) } }));
                return answer (200, c);
            }
            if (rest.startsWith ("contents/"))
            {
                const auto p = rest.fromFirstOccurrenceOf ("contents/", false, false);
                if (method == "GET") return files.count (p) > 0 ? answer (200, obj ({ { "sha", files[p].blob } })) : no (404, "Not Found");
                if (! may) return no (403, "Resource not accessible by personal access token");
                if (conflicts > 0) { --conflicts; return no (409, "is at another commit"); }
                if (files.count (p) > 0 && body["sha"].toString() != files[p].blob) return no (422, "sha wasn't supplied");
                juce::MemoryOutputStream m;
                juce::Base64::convertFromBase64 (m, body["content"].toString());
                const bool isNew = files.count (p) == 0;
                files[p] = { m.toUTF8(), blobOf (m.toUTF8()), me.account };
                return answer (isNew ? 201 : 200, obj ({ { "content", obj ({ { "sha", files[p].blob } }) } }));
            }
            if (rest == "releases" && method == "POST")
            {
                if (! may) return no (403, "Resource not accessible by personal access token");
                const auto id = next++;
                releases[id] = { id, body["name"].toString(), (bool) body["draft"], me.account };
                return answer (201, obj ({ { "id", id } }));
            }
            if (rest.startsWith ("releases/assets/"))
                for (auto& a : assets)
                    if (rest.endsWith ("/" + juce::String (a.id)))
                    {
                        if (auto* h = o.getResponseHeaders()) h->set ("Location", "https://storage.example/a" + juce::String (a.id));
                        return answer (302, {});
                    }
            if (rest.startsWith ("releases/"))
            {
                const auto id = rest.fromFirstOccurrenceOf ("releases/", false, false).getLargeIntValue();
                if (releases.count (id) == 0) return no (404, "Not Found");
                if (method == "DELETE") { releases.erase (id); assets.erase (std::remove_if (assets.begin(), assets.end(), [&] (auto& a) { return a.release == id; }), assets.end()); return answer (204, {}); }
                if (method == "PATCH") { releases[id].draft = (bool) body["draft"]; return answer (200, obj ({ { "id", id } })); }
                if (rest.endsWith ("/assets") && domain == "uploads.github.com")
                {
                    if (cutUploads > 0) { --cutUploads; return {}; }
                    assets.push_back ({ next++, url.getParameterValues()[0], url.getPostDataAsMemoryBlock(), id });
                    return answer (201, obj ({ { "id", assets.back().id } }));
                }
            }
            return no (404, "Not Found");
        }
    };

    inline juce::File tone (const juce::File& dir, const juce::String& name, double hz)
    {
        const auto f = dir.getChildFile (name + ".flac");
        juce::AudioBuffer<float> b (2, 48000);
        for (int i = 0; i < 48000; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, (float) (0.25 * std::sin (6.283185307 * hz * i / 48000.0)));
        f.deleteFile();
        juce::FlacAudioFormat flac;
        std::unique_ptr<juce::OutputStream> s = f.createOutputStream();
        if (auto w = flac.createWriterFor (s, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (2).withBitsPerSample (24))) w->writeFromAudioSampleBuffer (b, 0, 48000);
        return f;
    }

    inline sh::Outgoing stem (const juce::File& f, const juce::String& part, const juce::String& role)
    {
        sh::Outgoing o;
        o.audio = f; o.about.part = part; o.about.role = role; o.about.rate = 48000; o.about.channels = 2; o.about.length = 48000; o.about.tempo = "abc";
        return o;
    }

    inline void tests (te::Engine&, const juce::File& dir)
    {
        const auto d = dir.getChildFile ("shared");
        d.deleteRecursively(); d.createDirectory();
        Hub hub;
        tonkori::net::setStandIns ({ [&] (const juce::URL& u, const juce::URL::InputStreamOptions& o) { return hub.open (u, o); }, nullptr });
        const bool was = tonkori::net::unplugged();
        tonkori::net::setUnplugged (false);
        auto store = [&] (const char* token) { return sh::Store ("https://github.com/anna/song.git", token, d.getChildFile (juce::String ("cache ") + token)); };

        // who, where, and whether it will do
        auto anna = store ("own"), ben = store ("ben"), eve = store ("eve"), nobody = store ("nonsense");
        const auto known = anna.connect(), unknown = nobody.connect();
        hub.isPrivate = false;
        const auto open = ben.connect();
        hub.isPrivate = true;
        hub.mayWrite.erase ("Ben-B");
        const auto reader = ben.connect();
        hub.mayWrite.insert ("Ben-B");
        check (known.isEmpty() && anna.me().account == "anna" && anna.isOwner() && ! anna.hasProject() && unknown.contains ("does not know this token") && open.contains ("public") && reader.contains ("not write"),
               "A shared project: the token says who you are; a public repository, one you may only read and a dead token are each refused with the reason");
        check (sh::Store::repositoryFrom ("anna/song") == "anna/song" && sh::Store::repositoryFrom (" https://github.com/anna/song/ ") == "anna/song" && sh::Store::repositoryFrom ("git@github.com:anna/song.git") == "anna/song"
               && sh::Store::repositoryFrom ("song").isEmpty() && sh::Store::repositoryFrom ("anna/../x y").isEmpty(), "A repository is read from its name or its address, however it is pasted");

        const auto notHis = (ben.connect(), ben.start ("Song"));
        const auto begun = anna.start ("Song");
        check (notHis.contains ("Only the owner") && begun.isEmpty() && anna.hasProject() && anna.get().name == "Song", "Its owner begins the project; nobody else can");

        // Anna delivers two stems; Ben sees them, with who made them, and hears exactly what she sent
        std::vector<sh::Outgoing> two { stem (tone (d, "vox 1", 440), "Lead Vocal", "sang it"), stem (tone (d, "bass 1", 110), "Bass", "played it") };
        double furthest = 0;
        const auto sent = anna.deliver (two, "First take", [&] (const juce::String&, double p) { furthest = std::max (furthest, p); return true; });
        const auto came = ben.refresh();
        const auto* v1 = ben.get().current ("Lead Vocal");
        const bool credited = v1 != nullptr && v1->by == "anna" && v1->byName == "Anna" && v1->role == "sang it" && v1->note == "First take" && v1->committedBy == "anna" && v1->verified();
        const auto to = d.getChildFile ("ben").getChildFile ("vox.flac");
        const auto fetched = v1 != nullptr ? ben.fetch (*v1, to, nullptr) : juce::String ("none");
        juce::MemoryBlock a, b;
        d.getChildFile ("vox 1.flac").loadFileAsData (a); to.loadFileAsData (b);
        check (sent.isEmpty() && furthest > 0.99 && came.isEmpty() && ben.get().stems.size() == 2 && ben.get().parts().size() == 2 && credited && fetched.isEmpty() && a == b && a.getSize() > 1000,
               "Two stems delivered by one person are seen by another with who made each and what they did, checked against the account that put them there; the audio arrives byte for byte"
               + (sent.isEmpty() ? juce::String() : " [" + sent + "]") + (fetched.isEmpty() ? juce::String() : " [" + fetched + "]"));
        check (! hub.toldPlace.contains ("Bearer"), "The token goes to GitHub only, not to the place it sends you to for a file");

        // Ben's version follows hers, and is in use; both stay
        std::vector<sh::Outgoing> his { stem (tone (d, "bass 2", 98), "Bass", "played it again, lower") };
        const auto answered = ben.deliver (his, {}, nullptr);
        anna.refresh();
        const auto versions = anna.get().versions ("Bass");
        const auto* inUse = anna.get().current ("Bass");
        check (answered.isEmpty() && versions.size() == 2 && inUse != nullptr && inUse->by == "Ben-B" && inUse->verified() && inUse->replaces == versions[0]->id && anna.get().versionOf (*inUse) == 2 && ! anna.get().undecided ("Bass"),
               "A new version names the one it follows and is in use; the old one stays, still in its maker's name");

        // two follow the same one: the owner chooses, and only she can
        std::vector<sh::Outgoing> hers { stem (tone (d, "bass 3", 82), "Bass", "synth") };
        hers[0].about.replaces = versions[0]->id;
        {
            auto stale = store ("eve");
            stale.connect();
            const auto before = hub.files;                       // Eve and Ben both saw only the second; both follow it
            std::vector<sh::Outgoing> e1 { stem (tone (d, "bass 4", 73), "Bass", "another") }, b1 { stem (tone (d, "bass 5", 65), "Bass", "and another") };
            ben.refresh();
            const auto r1 = stale.deliver (e1, {}, nullptr), r2 = ben.deliver (b1, {}, nullptr);
            // (Ben delivered without having looked again: his follows the second too)
            anna.refresh();
            const bool twoTips = r1.isEmpty() && r2.isEmpty() && anna.get().undecided ("Bass");
            const auto first = anna.get().versions ("Bass")[2]->id;
            const auto refused = ben.choose ("Bass", first), chosen = anna.choose ("Bass", first);
            ben.refresh();
            check (twoTips && refused.contains ("Only anna") && chosen.isEmpty() && ben.get().current ("Bass")->id == first && ! ben.get().undecided ("Bass"),
                   "Two versions that follow the same one: both are kept, the owner chooses, and everyone sees her choice; nobody else can");
        }

        // a race is tried again; a cut line leaves nothing behind
        hub.conflicts = 2;
        std::vector<sh::Outgoing> keys { stem (tone (d, "keys", 330), "Keys", "played") };
        const auto raced = anna.deliver (keys, {}, nullptr);
        hub.cutUploads = 1;
        const auto releases = hub.releases.size(), assets = hub.assets.size(), files = hub.files.size();
        std::vector<sh::Outgoing> cut { stem (tone (d, "cut", 210), "Strings", "arranged") };
        const auto broken = anna.deliver (cut, {}, nullptr);
        const auto stopped = anna.deliver (cut, {}, [] (const juce::String& s, double) { return ! s.startsWith ("Sent"); });
        check (raced.isEmpty() && broken.contains ("Nothing was delivered") && stopped == "cancelled" && hub.releases.size() == releases && hub.assets.size() == assets && hub.files.size() == files,
               "Two people writing in the same moment: it is tried again. A line that is cut, or Cancel, leaves nothing half delivered");
        const auto again = anna.deliver (keys, {}, nullptr);
        check (again.contains ("already"), "The very same audio is not delivered twice");

        // somebody signs with another's name; somebody writes nonsense; a stem that was changed on the way
        {
            auto forged = hub.files;
            for (auto& [p, f] : forged)
                if (p.startsWith ("tonkori/people/anna/"))
                {
                    const auto t = f.text.replace (anna.get().versions ("Lead Vocal")[0]->id, juce::String::repeatedString ("ab", 32)).replace ("Lead Vocal", "Lead Vocal 2").replace ("sang it", "../../../etc");
                    hub.files["tonkori/people/anna/forged.json"] = { t, Hub::blobOf (t), "eve" };
                    break;
                }
            hub.files["tonkori/people/eve/broken.json"] = { "{ not json", Hub::blobOf ("{ not json"), "eve" };
            hub.files["tonkori/people/eve/odd.json"] = { "{\"tonkoriDelivery\":1,\"by\":\"eve\",\"stems\":[{\"id\":\"../x\",\"part\":\"X\"},7]}", Hub::blobOf ("odd"), "eve" };
            const auto r = anna.refresh();
            const auto* f = anna.get().find (juce::String::repeatedString ("ab", 32));
            check (r.isEmpty() && f != nullptr && ! f->verified() && f->committedBy == "eve" && f->by == "anna" && anna.get().versions ("X").empty(),
                   "A delivery in somebody else's name is shown as put there by the account that really did; a file that is not a delivery is passed over");
            auto& s = hub.assets.front();
            static_cast<char*> (s.data.getData())[500] ^= 1;
            const auto bad = d.getChildFile ("ben").getChildFile ("bad.flac");
            const auto why = ben.fetch (*ben.get().versions ("Lead Vocal")[0], bad, nullptr);
            check (why.isNotEmpty() && ! bad.existsAsFile(), "A stem that is not the one that was delivered is not kept (" + why.substring (0, 90) + ")");
        }

        // nothing is asked for twice, and nothing at all with Unplugged on
        anna.refresh();
        const int before = hub.asked;
        anna.refresh();
        const int cost = hub.asked - before;
        tonkori::net::setUnplugged (true);
        const int asked = hub.asked;
        const auto closed = anna.refresh();
        tonkori::net::setUnplugged (was);
        check (cost == 1 && closed.contains ("Unplugged") && hub.asked == asked, "Looking again with nothing new is one request; with Unplugged on there is none");
        tonkori::net::setStandIns ({});
        d.deleteRecursively();
    }
}
