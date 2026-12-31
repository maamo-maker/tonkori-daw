// Included by EngineSelfTest.cpp. Shared projects with per-stem authorship (group 234), against a GitHub of the test's own that
// answers as the real one is documented to (SharedHub.h). Nothing leaves this machine.

#include "shared/SharedProject.h"
#include "net/Gate.h"
#include "SharedHub.h"

namespace sharedtest
{
    namespace sh = tonkori::shared;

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
                if (p.startsWith ("tonkori/people/anna/") && f.text.contains (anna.get().versions ("Lead Vocal")[0]->id))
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

        // what people say about a stem: notes, requests that stay open until they are done, approvals that can be taken back
        {
            using K = sh::Word::Kind;
            anna.refresh(); ben.refresh(); eve.connect();
            const auto vox = anna.get().current ("Lead Vocal")->id, bass = anna.get().current ("Bass")->id;
            const auto say = [] (sh::Store& s, K kind, const juce::String& stemId, const juce::String& text, double at = -1.0, const juce::String& answers = {})
            {
                sh::Word w;
                w.kind = kind; w.stem = stemId; w.text = text; w.seconds = at; w.answers = answers;
                return s.say (w);
            };
            const auto maker = anna.get().find (vox)->by;
            auto& other = maker == "anna" ? ben : anna;
            auto& own = maker == "anna" ? anna : ben;
            const auto a = say (other, K::note, vox, "The breath before the bridge is lovely", 83.25), b = say (other, K::request, vox, "Sing the second line again?", 12.5), c = say (eve, K::note, bass, "No place in particular");
            own.refresh();
            const auto said = own.get().said (vox);
            check (a.isEmpty() && b.isEmpty() && c.isEmpty() && said.size() == 2 && said[0]->text == "The breath before the bridge is lovely" && std::abs (said[0]->seconds - 83.25) < 1e-9
                       && said[0]->byName == other.me().name && said[0]->verified() && said[1]->kind == K::request && own.get().said (bass).size() == 1 && own.get().said (bass)[0]->seconds < 0,
                   "What somebody says about a stem reaches the others: who, when, and where in the song");
            const bool open = own.get().openRequests ("Lead Vocal").size() == 1 && own.get().doneBy (*said[1]) == nullptr;
            const auto asked = said[1]->id;                                      // (what is said anew is read anew: `said` is of before)
            const auto e = say (own, K::done, vox, {}, -1.0, asked), again = say (own, K::done, vox, {}, -1.0, asked);
            other.refresh();
            const auto* r = other.get().findWord (asked);
            check (open && e.isEmpty() && again.isEmpty() && r != nullptr && other.get().openRequests ("Lead Vocal").empty() && other.get().doneBy (*r) != nullptr && other.get().doneBy (*r)->by == own.me().account,
                   "A request is open until somebody says it is done, and then for everyone");
            const auto self = say (own, K::approval, vox, {}), yes = say (other, K::approval, vox, {}), too = say (eve, K::approval, vox, {});
            own.refresh();
            const auto two = own.get().approvedBy (vox);
            const auto back = say (other, K::withdrawn, vox, {});
            own.refresh();
            const auto one = own.get().approvedBy (vox);
            check (self.contains ("yours") && yes.isEmpty() && too.isEmpty() && two.size() == 2 && back.isEmpty() && one.size() == 1 && one[0] == "Eve" && own.get().approvedBy (bass).isEmpty(),
                   "A version is approved by the others, by name, never by its maker, and an approval can be taken back (" + two.joinIntoString (", ") + ", then " + one.joinIntoString (", ") + ")");
            const auto nothing = say (own, K::note, vox, "  \n "), nowhere = say (own, K::note, juce::String::repeatedString ("0", 64), "x");
            check (nothing.isNotEmpty() && nowhere.contains ("not in the project"), "An empty note is not sent, nor one about nothing");
            // somebody approves in another's name, and a file from a newer version holds a kind this one does not know
            auto forged = sh::toJson (*[&] { static sh::Word w; w.kind = K::approval; w.id = "20260101-000000-abcdef12"; w.stem = bass; w.by = "Ben-B"; w.byName = "Ben"; w.at = juce::Time::getCurrentTime(); return &w; }());
            const auto ft = juce::JSON::toString (forged), nt = ft.replace ("approval", "song").replace ("abcdef12", "abcdef13");
            hub.files["tonkori/people/Ben-B/word-1.json"] = { ft, Hub::blobOf (ft), "eve" };
            hub.files["tonkori/people/eve/word-2.json"] = { nt, Hub::blobOf (nt), "eve" };
            const auto count = anna.get().words.size();
            const auto f = anna.refresh();
            check (f.isEmpty() && ! anna.get().approvedBy (bass).contains ("Ben") && anna.get().words.size() <= count + 6 && anna.get().findWord ("20260101-000000-abcdef13") == nullptr,
                   "An approval in somebody else's name does not count, and what a newer version says is passed over");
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
