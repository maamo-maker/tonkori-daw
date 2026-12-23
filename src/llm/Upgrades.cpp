#include "Upgrades.h"
#include "../net/Gate.h"
#include "../ai/AiCore.h"

namespace tonkori::llm
{
    juce::var rowOf (const Model& m)
    {
        return ai::object ({ { "id", m.id }, { "role", m.role == Role::deep ? "deep" : m.role == Role::search ? "search" : m.role == Role::ci ? "ci" : "quick" }, { "name", m.name }, { "file", m.file }, { "bytes", m.bytes },
                             { "sha256", m.sha256 }, { "link", m.link }, { "weights", m.weights }, { "maker", m.maker }, { "page", m.page }, { "licence", m.licence }, { "context", m.context },
                             { "workingBytes", m.workingBytes }, { "thinking", m.thinking } });
    }

    static int engineNumber (const juce::String& tag) { return tag.retainCharacters ("0123456789").getIntValue(); }
    int engineHere() { static const int n = engineNumber (juce::JSON::parse (juce::String::fromUTF8 (TonkoriLlmData::models_json, TonkoriLlmData::models_jsonSize))["engine"].toString()); return n; }

    std::optional<Catalog> readCatalog (const juce::String& json, juce::String& why)
    {
        why = {};
        auto refuse = [&why] (const juce::String& s) -> std::optional<Catalog> { why = "The list of models " + s + ", and was not used."; return {}; };
        juce::var v;
        if (juce::JSON::parse (json, v).failed() || ! v.isObject()) return refuse ("could not be read: it is damaged, or something else answered in its place");
        if ((int) v["catalog"] != 1) return refuse ("is of a kind this Tonkori does not know");
        auto* rows = v["models"].getArray();
        if (rows == nullptr) return refuse ("is not whole");
        Catalog c;
        c.published = v["published"].toString();
        if (rows->isEmpty()) return c;
        const auto models = parseModels (json, why);                 // the same rules as for the app's own list
        if (models.size() != (size_t) rows->size()) return refuse ("has a row that is not whole");
        for (int i = 0; i < rows->size(); ++i)
        {
            const auto& m = models[(size_t) i];
            if (! m.link.startsWith ("https://") || m.file != juce::File::createLegalFileName (m.file) || ! m.file.endsWithIgnoreCase (".gguf") || m.licence.isEmpty()) return refuse ("has a row that is not as it should be (" + m.id + ")");
            c.models.push_back ({ m, (*rows)[i]["engine"].toString().isNotEmpty() ? engineNumber ((*rows)[i]["engine"].toString()) : 0, (*rows)[i]["about"].toString() });
        }
        return c;
    }

    std::vector<Offer> offersOf (const Catalog& c, const std::vector<Model>& known, int engine, juce::int64 memory)
    {
        std::vector<Offer> out;
        for (auto& l : c.models)
        {
            const Model* have = nullptr;
            for (auto& m : known) if (m.sha256 == l.model.sha256) have = &m;
            const bool ours = have != nullptr && findModel (have->id) != nullptr;          // the app came with it in its list
            if (l.model.role == Role::ci || ours || (have != nullptr && (have->id == "quick" || have->id == "deep" || have->id == "search"))) continue;
            Offer o;
            o.listed = l;
            const auto needs = l.model.bytes + l.model.workingBytes;
            // the search model's numbers are of one kind with it: another one comes with a Tonkori that knows how to make them anew
            if (l.engine > engine || l.model.role == Role::search) { o.is = Offer::Is::needsTonkori; o.words = "It needs a newer Tonkori than this one."; }
            else if (needs > memory - memory / 4) { o.is = Offer::Is::needsMemory; o.words = "It needs " + gigabytes (needs, 0) + " of memory beside everything else, and this Mac has " + juce::String (juce::roundToInt ((double) memory / 1073741824.0)) + " GB in all."; }
            else if (have != nullptr) { o.is = Offer::Is::here; o.words = "It is in the list of Models on this Mac."; }
            else o.words = "A download of " + gigabytes (l.model.bytes) + ". It goes beside the one that answers now, which stays.";
            out.push_back (std::move (o));
        }
        return out;
    }

    //==============================================================================
    Upgrades::Upgrades (std::shared_ptr<Service> s, juce::PropertiesFile& p, juce::File onThisMac, int e, juce::int64 m, std::function<juce::Time()> c)
        : service (std::move (s)), props (p), folder (std::move (onThisMac)), engine (e), memory (m), clock (c ? std::move (c) : [] { return juce::Time::getCurrentTime(); })
    {
    }

    juce::String Upgrades::keep (const juce::String& json)
    {
        juce::String why;
        if (! readCatalog (json, why)) return why;
        folder.createDirectory();
        const auto f = folder.getChildFile ("catalog.json");
        juce::TemporaryFile t (f);
        if (! t.getFile().replaceWithText (json, false, false, "\n") || ! t.overwriteTargetFileWithTemporary()) return "The list of models could not be kept on this Mac.";
        props.setValue ("tkLlmCatalogAt", clock().toISO8601 (true));
        return {};
    }

    std::optional<Catalog> Upgrades::kept() const
    {
        const auto f = folder.getChildFile ("catalog.json");
        juce::String why;
        return f.existsAsFile() ? readCatalog (f.loadFileAsString(), why) : std::nullopt;
    }

    juce::String Upgrades::look (const Cancelled& cancelled)
    {
        props.setValue ("tkLlmCatalogTried", clock().toISO8601 (true));
        juce::String refused;
        const auto o = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (15000).withNumRedirectsToFollow (5)
                           .withExtraHeaders ("User-Agent: Tonkori-DAW\r\n");
        auto in = net::open (net::What::catalog, juce::URL (address), o, refused);
        if (in == nullptr) return refused.isNotEmpty() ? refused : juce::String ("The list of models could not be reached. Is this Mac online?");
        juce::MemoryOutputStream all;
        char part[16384];
        while (! in->isExhausted() && all.getDataSize() < 4000000)
        {
            if (cancelled && cancelled()) return "Stopped.";
            const int n = in->read (part, (int) sizeof (part));
            if (n <= 0) break;
            all.write (part, (size_t) n);
        }
        return keep (all.toString());
    }

    void Upgrades::lookIfDue (const Cancelled& cancelled)
    {
        if (net::unplugged()) return;
        auto daysSince = [this] (const char* key) { const auto s = props.getValue (key); return s.isEmpty() ? 1.0e9 : (clock() - juce::Time::fromISO8601 (s)).inDays(); };
        if (daysSince ("tkLlmCatalogAt") < 30.0 || daysSince ("tkLlmCatalogTried") < 1.0) return;
        look (cancelled);                                            // quiet: the page says when it was last found
    }

    juce::String Upgrades::lookNow (const Cancelled& cancelled)
    {
        net::LetOutOnce once (net::What::catalog);
        return look (cancelled);
    }

    juce::String Upgrades::take (const juce::File& f) { return f.getSize() > 4000000 ? juce::String ("That is not a list of models.") : keep (f.loadFileAsString()); }

    juce::String Upgrades::whenWords() const
    {
        const auto s = props.getValue ("tkLlmCatalogAt");
        return s.isEmpty() ? juce::String ("Not looked for yet") : "Looked for on " + juce::String (juce::Time::fromISO8601 (s).getDayOfMonth()) + juce::Time::fromISO8601 (s).formatted (" %B %Y");
    }

    std::vector<Offer> Upgrades::offers() const
    {
        const auto c = kept();
        return c ? offersOf (*c, service->list(), engine, memory) : std::vector<Offer>();
    }

    juce::String Upgrades::add (const juce::String& id)
    {
        for (auto& o : offers())
            if (o.listed.model.id == id)
            {
                if (o.is == Offer::Is::here) return {};
                if (o.is != Offer::Is::offered) return o.words;
                if (findModel (id, service->list()) != nullptr) return "There is another model of that name here.";
                service->add (o.listed.model);
                service->change ([&] (Settings& s)
                {
                    juce::String wrong;
                    auto rows = s.added.isNotEmpty() ? juce::JSON::parse (s.added)["models"] : juce::var (juce::Array<juce::var>());
                    if (! rows.isArray()) rows = juce::Array<juce::var>();
                    rows.append (rowOf (o.listed.model));
                    s.added = juce::JSON::toString (ai::object ({ { "models", rows } }), true);
                    s.keepCopy[id] = false;                          // a copy on this Mac when it has the place, not before
                });
                return {};
            }
        return "The list has no such model.";
    }

    //==============================================================================
    static juce::String placeOf (Role r) { return r == Role::deep ? "deep" : "quick"; }

    void Upgrades::putInPlace (const juce::String& id, double before, double after)
    {
        const auto* to = findModel (id, service->list());
        if (to == nullptr) return;
        const auto* from = service->standing (to->role);
        if (from == nullptr || from->id == to->id) return;
        service->change ([&] (Settings& s)
        {
            auto& p = s.standing[placeOf (to->role)];
            p.before.add (from->id);
            p.now = to->id;
            const auto copy = s.keepCopy.find (from->id);
            s.keepCopy[to->id] = copy != s.keepCopy.end() && copy->second;
            s.keepCopy[from->id] = false;
        });
        service->removeCopy (*from);                                 // the copy on this Mac alone: its file on the drive stays
        service->wantCopies();
        Change c;
        c.place = placeOf (to->role); c.from = from->id; c.to = to->id; c.fromName = from->name; c.toName = to->name; c.before = before; c.after = after;
        note (c);
        service->lookAgain();
    }

    bool Upgrades::canGoBack (Role r) const
    {
        const auto s = service->settings();
        const auto i = s.standing.find (placeOf (r));
        return i != s.standing.end() && ! i->second.before.isEmpty();
    }

    void Upgrades::goBack (Role r)
    {
        const auto* from = service->standing (r);
        const Model* to = nullptr;
        if (! canGoBack (r) || from == nullptr) return;
        service->change ([&] (Settings& s)
        {
            auto& p = s.standing[placeOf (r)];
            p.now = p.before[p.before.size() - 1];
            p.before.remove (p.before.size() - 1);
            to = findModel (p.now, service->list());
            if (to != nullptr) { s.keepCopy[to->id] = s.keepCopy[from->id]; s.keepCopy[from->id] = false; }
        });
        service->removeCopy (*from);
        service->wantCopies();
        Change c;
        c.place = placeOf (r); c.from = from->id; c.fromName = from->name; c.back = true;
        if (to != nullptr) { c.to = to->id; c.toName = to->name; }
        for (auto& x : changes()) if (x.to == c.from && ! x.back) { c.before = x.after; c.after = x.before; }
        note (c);
        service->lookAgain();
    }

    juce::String Upgrades::remove (const juce::String& id)
    {
        const auto* m = findModel (id, service->list());
        if (m == nullptr) return "There is no such model here.";
        for (auto r : { Role::quick, Role::deep }) if (const auto* now = service->standing (r); now != nullptr && now->id == id) return m->name + " answers now. Put another in its place first.";
        if (service->loadedModel() == id) service->unload();
        service->removeCopy (*m);
        service->change ([&] (Settings& s) { for (auto& [place, p] : s.standing) { juce::ignoreUnused (place); p.before.removeString (id); } });
        const auto place = service->look (*m);
        if (place.file.existsAsFile() && ! place.file.deleteFile()) return "Its file could not be removed: " + place.file.getFullPathName();
        service->lookAgain();
        return {};
    }

    //==============================================================================
    static juce::File grownFile (const Service& s, const juce::File& mac) { const auto d = s.folder(); return (d.isDirectory() ? d : mac).getChildFile ("exam").getChildFile ("Grown.json"); }

    std::vector<Upgrades::Change> Upgrades::changes() const
    {
        std::vector<Change> out;
        const auto v = juce::JSON::parse (grownFile (*service, folder));
        if (auto* list = v.getArray())
            for (auto& x : *list)
                out.push_back ({ x["when"].toString(), x["place"].toString(), x["from"].toString(), x["to"].toString(), x["fromName"].toString(), x["toName"].toString(), (double) x["before"], (double) x["after"], (bool) x["back"] });
        return out;
    }

    void Upgrades::note (const Change& c)
    {
        const auto f = grownFile (*service, folder);
        auto v = juce::JSON::parse (f);
        if (! v.isArray()) v = juce::Array<juce::var>();
        v.append (ai::object ({ { "when", clock().formatted ("%Y-%m-%d") }, { "place", c.place }, { "from", c.from }, { "to", c.to }, { "fromName", c.fromName }, { "toName", c.toName }, { "before", c.before }, { "after", c.after }, { "back", c.back } }));
        f.getParentDirectory().createDirectory();
        juce::TemporaryFile t (f);
        if (t.getFile().replaceWithText (juce::JSON::toString (v), false, false, "\n")) t.overwriteTargetFileWithTemporary();
    }
}
