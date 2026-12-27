#pragma once
// A GitHub for the tests and the robot, in this process: it answers as the real one is documented to. Tokens and accounts, a
// private repository (anna/song), files with their blobs and the account that committed each, releases and their files, conflicts,
// redirects. It stands in at the app's one gate to the network (net::setStandIns), so nothing leaves the machine.

#include "../src/shared/SharedProject.h"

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
}
