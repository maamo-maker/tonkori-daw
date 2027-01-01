// The colours of what is sounding, everywhere sound is shown (group 255). The owner, 30 Dec: "add in comparisonics in everything
// relevant in the Tonkori application this includes plugins etc...". One palette (ui/FrequencyColour.h): here every plug-in's window
// is drawn twice from the same moment, with the colours and without; what differs is where they are, and there they must run as the
// pitches do. Then the parts whose colours move: a level's history, a goniometer, the meter bridge, a space.

#include "ui/FrequencyColour.h"
#include "ui/ProMeters.h"
#include "fx/DynCore.h"
#include "fx/MeterKit.h"

namespace frequencycolourtest
{
    namespace fx = tonkori::fx; namespace ui = tonkori::ui; namespace sp = tonkori::ui::spectral; using everyplugintest::rate; using everyplugintest::block; using everyplugintest::every;

    /** Which region's hue this is, 0 (blue) to 6 (cyan); -1 for one with none (white, for air, among them). */
    inline double regionOf (juce::Colour c)
    {
        if (c.getSaturation() < 0.22f || c.getBrightness() < 0.10f) return -1.0;
        double at = -1.0; float least = 0.05f;
        for (int i = 0; i <= 62; ++i) { const float d = std::abs (sp::lerpPalette (sp::regionColours(), i / 10.0).getHue() - c.getHue()), turn = juce::jmin (d, 1.0f - d); if (turn < least) { least = turn; at = i / 10.0; } }
        return at;
    }
    inline juce::Image shot (juce::Component& c, bool colours) { sp::inSpectra() = colours; juce::Image im (juce::Image::ARGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType()); { juce::Graphics g (im); c.paintEntireComponent (g, false); } sp::inSpectra() = true; return im; }

    /** What the colours changed in part of a window, column by column: the middle one of the regions its pixels have. */
    struct Columns { std::vector<std::pair<int, double>> at; int changed = 0; juce::Rectangle<int> where; };
    inline Columns columns (const juce::Image& on, const juce::Image& off, juce::Rectangle<int> part, int step = 4)
    {
        Columns r; part = part.getIntersection (on.getBounds());
        for (int x = part.getX(); x + step <= part.getRight(); x += step)
        {
            std::vector<double> v;
            for (int y = part.getY(); y < part.getBottom(); ++y) for (int k = 0; k < step; ++k)
                if (const auto a = on.getPixelAt (x + k, y); a != off.getPixelAt (x + k, y)) { ++r.changed; r.where = r.where.isEmpty() ? juce::Rectangle<int> (x + k, y, 1, 1) : r.where.getUnion ({ x + k, y, 1, 1 }); if (const double q = regionOf (a); q >= 0.0) v.push_back (q); }
            if (v.size() >= 3) { std::sort (v.begin(), v.end()); r.at.push_back ({ x, v[v.size() / 2] }); }
        }
        return r;
    }
    inline bool same (const juce::Image& a, const juce::Image& b)
    {
        if (a.getBounds() != b.getBounds()) return false;
        const juce::Image::BitmapData x (a, juce::Image::BitmapData::readOnly), y (b, juce::Image::BitmapData::readOnly);
        for (int r = 0; r < x.height; ++r) if (std::memcmp (x.getLinePointer (r), y.getLinePointer (r), (size_t) (x.width * x.pixelStride)) != 0) return false;
        return true;
    }
    /** From low to high: never back by more than a little, from the bottom of the palette to its top. */
    inline juce::String rises (const Columns& c, double from = 1.2, double to = 5.0)
    {
        if (c.at.size() < 12) return "only " + juce::String ((int) c.at.size()) + " columns of colour";
        int back = 0; double most = 0.0, least = 9.0; for (auto& [x, v] : c.at) { back += v < most - 0.45; most = std::max (most, v); least = std::min (least, v); }
        if (back > (int) c.at.size() / 20) return juce::String (back) + " of " + juce::String ((int) c.at.size()) + " columns lower than the one before";
        return least > from || most < to ? "from " + juce::String (least, 1) + " to " + juce::String (most, 1) : juce::String();
    }

    static void tests (te::Engine&, const juce::File& root)
    {
        const auto was = ui::colours::schemeName; const double tau = juce::MathConstants<double>::twoPi;
        // ===== every plug-in
        {
            // (which have a pitch axis; which have a sound or a space that changes colour in time; which show the sound itself in one colour)
            const juce::StringArray axis { "eq.parametric", "eq.passive", "eq.graphic", "eq.precision", "eq.dynamic", "eq.match", "eq.program", "strip.channel", "strip.bus", "strip.deskEq", "strip.desk", "master.imager", "master.exciter", "master.multiband", "fx.reverb", "fx.lapidary" },
                other { "util.redither", "fx.yenisei", "inst.yenisei" },          // (an axis of equal hertz, nearly all of it air; the overtones of one low note, under the song's own line)
                moving { "dyn.dynamics", "fx.space", "strip.channel", "strip.bus" }, trace { "meter.phase", "meter.loudness" };
            juce::StringArray found, wrong, plain; const bool say = juce::SystemStats::getEnvironmentVariable ("TONKORI_EVERY_SEARCH", {}).isNotEmpty(); int windows = 0;
            for (auto* scheme : { "Paper", "Ink" })
            {
                if (auto* q = ui::findPalette (scheme)) ui::applyPalette (*q);
                ui::LookAndFeel laf; juce::LookAndFeel::setDefaultLookAndFeel (&laf);
                for (auto& e : fx::catalogue())
                {
                    auto p = everyplugintest::make (e.info.id); if (p == nullptr) continue; everyplugintest::preset (*p, juce::jmin (1, (int) p->factoryPresets().size() - 1)); p->prepareToPlay (rate, block);
                    if (e.info.id == "eq.match") { fx::matchEqCapture (*p, 0); everyplugintest::play (*p, 1.1); fx::matchEqCapture (*p, 1); everyplugintest::play (*p, 1.1); fx::matchEqCapture (*p, -1); fx::matchEqWait (*p, 8000); }
                    if (e.info.id == "fx.space") fx::spaceWaitForTest (*p, 8000);
                    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded()); if (ed == nullptr) continue; ed->setTopLeftPosition (30, 30); ed->addToDesktop (0); ed->setVisible (true); ++windows;
                    // (a history until it holds forty moments, however long the machine takes: half a second of it was three columns here and
                    // none on a busy Mac, 31 Dec. TONKORI_EVERY_WAIT makes this machine as slow)
                    static const int wait = juce::jmax (1, juce::SystemStats::getEnvironmentVariable ("TONKORI_EVERY_WAIT", "50").getIntValue()); fx::HistoryView* history = nullptr; every (*ed, [&] (juce::Component& c) { if (auto* h = dynamic_cast<fx::HistoryView*> (&c); h != nullptr && h->isShowing()) history = h; });
                    const auto until = juce::Time::getMillisecondCounter() + 30000;
                    for (int k = 0; k < 8 || (history != nullptr && history->moments() < 40 && juce::Time::getMillisecondCounter() < until); ++k) { everyplugintest::play (*p, 0.2); juce::MessageManager::getInstance()->runDispatchLoopUntil (wait); }
                    // the same moment, with and without
                    juce::Image on, off;
                    // (some windows draw their picture on a thread of their own, and a new one can come between the two: then the window has moved,
                    // not changed colour. The first is taken again after the second, and all of it again until they are the same)
                    for (int k = 0; k < 20; ++k) { on = shot (*ed, true); off = shot (*ed, false); if (same (on, shot (*ed, true))) break; juce::Thread::sleep (40); }
                    std::vector<juce::Component*> all; every (*ed, [&] (juce::Component& c) { if (c.isShowing() && ! c.getBounds().isEmpty()) all.push_back (&c); });
                    auto place = [&] (juce::Component* c) { return ed->getLocalArea (c, c->getLocalBounds()); };
                    std::vector<std::pair<juce::Component*, Columns>> parts;
                    for (auto* c : all) if (auto k = columns (on, off, place (c)); k.changed > 20) { bool inner = false; for (auto* o : all) if (o != c && c->isParentOf (o) && place (o).contains (k.where)) inner = true; if (! inner) parts.push_back ({ c, k }); }
                    // (a panel that holds two displays is not one of them)
                    parts.erase (std::remove_if (parts.begin(), parts.end(), [&] (auto& a) { for (auto& b : parts) if (b.first != a.first && a.first->isParentOf (b.first)) return true; return false; }), parts.end());
                    const auto name = e.info.name + " in " + scheme;
                    if (say && ! parts.empty()) { std::cout << "    " << e.info.id << " " << scheme << ":"; for (auto& [c, k] : parts) std::cout << " " << typeid (*c).name() << " " << k.changed << " px, " << k.at.size() << " columns, " << (k.at.empty() ? 0.0 : k.at.front().second) << " to " << (k.at.empty() ? 0.0 : k.at.back().second) << ";"; std::cout << std::endl; }
                    if (! parts.empty()) found.addIfNotAlreadyThere (e.info.id);
                    if (const auto to = juce::SystemStats::getEnvironmentVariable ("TONKORI_EVERY_PICS", {}); to.isNotEmpty() && ! parts.empty()) { const auto f = juce::File (to).getChildFile (e.info.id + "-" + scheme + ".png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (on, os); }
                    if (axis.contains (e.info.id))
                    {
                        juce::String best = "nothing in colour"; for (auto& [c, k] : parts) if (dynamic_cast<fx::HistoryView*> (c) == nullptr) { const auto r = rises (k); if (r.isEmpty()) { best = {}; break; } best = r; }
                        if (best.isNotEmpty()) wrong.add (name + ": " + best);
                    }
                    if (moving.contains (e.info.id)) { bool ok = false; for (auto& [c, k] : parts) ok = ok || (k.at.size() >= 8 && (e.info.id == "fx.space" || dynamic_cast<fx::HistoryView*> (c) != nullptr)); if (! ok) wrong.add (name + ": its history has no colour"); }
                    if (other.contains (e.info.id)) { int columnsSeen = 0; for (auto& [c, k] : parts) columnsSeen = std::max (columnsSeen, (int) k.at.size()); if (columnsSeen < 40) wrong.add (name + ": only " + juce::String (columnsSeen) + " columns of colour"); }
                    if (trace.contains (e.info.id)) { bool ok = false; for (auto& [c, k] : parts) ok = ok || dynamic_cast<fx::Goniometer*> (c) != nullptr; if (! ok) wrong.add (name + ": its trace has no colour"); }
                    p->editorBeingDeleted (ed.get()); ed = nullptr;
                }
                juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
            }
            for (auto& id : found) if (! axis.contains (id) && ! moving.contains (id) && ! trace.contains (id) && ! other.contains (id)) plain.add (id);
            for (auto* l : { &axis, &moving, &trace, &other }) for (auto& id : *l) if (fx::create (id) != nullptr && ! found.contains (id)) wrong.addIfNotAlreadyThere (id + ": no colours in its window");
            check (wrong.isEmpty(), "Frequency colours: in every plug-in that shows pitch or a sound's course (" + juce::String (found.size()) + " of them, in Paper and in Ink), from blue for the lowest to white for air" + everyplugintest::list (wrong, 5000));
            check (plain.isEmpty(), "Frequency colours: and nowhere they were not meant" + everyplugintest::list (plain));
        }
        if (auto* q = ui::findPalette ("Ink")) ui::applyPalette (*q);

        // ===== the ear: a tone in the middle of a region is that region; silence is none
        {
            fx::SpectrumTap tap; juce::StringArray wrong; const auto& e = sp::bandEdges();
            for (int b = 0; b < sp::numBands; ++b)
            {
                const double hz = std::sqrt (e[(size_t) b] * e[(size_t) b + 1]); juce::AudioBuffer<double> x (1, 4096); for (int i = 0; i < 4096; ++i) x.setSample (0, i, 0.1 * std::sin (tau * hz * i / rate)); double r = 0.0;
                for (int k = 0; k < 14; ++k) { tap.push (x, 1); r = tap.region (rate); } if (std::abs (r - b) > 0.35) wrong.add (juce::String (juce::roundToInt (hz)) + " Hz: " + juce::String (r, 2) + ", not " + juce::String (b));
            }
            juce::AudioBuffer<double> none (1, 4096); none.clear(); tap.push (none, 1); if (tap.region (rate) != -1.0) wrong.add ("silence has a colour");
            check (wrong.isEmpty(), "Frequency colours: what sounds now is told apart, region by region" + everyplugintest::list (wrong));
        }

        // ===== a level's history: a low note, then a high one, then nothing
        {
            double now = 1.0; int ticks = 0; fx::DynMeters::Snapshot s; s.in = s.out = -10.0f; fx::HistoryView h ([&] { ++ticks; return s; }, [&] { return now; }); h.setSize (480, 120); h.addToDesktop (0); h.setVisible (true); // (so many moments of it, however long the machine takes: a busy Mac drew a third of what was asked for in a second)
            auto run = [&] (int moments) { const int to = ticks + moments; for (const auto end = juce::Time::getMillisecondCounter() + 30000; ticks < to && juce::Time::getMillisecondCounter() < end;) juce::MessageManager::getInstance()->runDispatchLoopUntil (20); };
            run (45); now = 5.0; run (45); now = -1.0; run (30);
            const auto on = shot (h, true), off = shot (h, false); const auto k = columns (on, off, h.getLocalBounds()); int low = 0, high = 0; bool order = true; for (auto& [x, v] : k.at) { if (std::abs (v - 1.0) < 0.4) { ++low; order = order && high == 0; } else if (std::abs (v - 5.0) < 0.4) ++high; }
            const bool quiet = k.at.empty() || k.at.back().first < 470;
            // what is taken away, in Dynamics: a red edge under a dimmed part, and none where nothing is
            s.gr = -10.0f; run (20); int red = 0; { const auto im = shot (h, true); for (int x = 474; x < 479; ++x) for (int y = 50; y < 70; ++y) { const auto c = im.getPixelAt (x, y); red += c.getSaturation() > 0.5f && c.getBrightness() > 0.5f; } }
            check (red >= 4, "Frequency colours: over them, gain reduction has a red edge, where there is some (" + juce::String (red) + " pixels at 10 of 20 dB)");
            check (low > 10 && high > 10 && order && quiet, "Frequency colours: a level's history keeps each moment's own (" + juce::String (low) + " columns of the low note, then " + juce::String (high) + " of the high one, and none for silence)");
        }

        // ===== the goniometers and the meter bridge
        {
            juce::StringArray wrong;
            for (auto [hz, region] : { std::pair<double, double> { 95.0, 1.0 }, { 3870.0, 5.0 } })
            {
                juce::AudioBuffer<double> x (2, 9600); for (int i = 0; i < 9600; ++i) { x.setSample (0, i, 0.3 * std::sin (tau * hz * i / rate)); x.setSample (1, i, 0.3 * std::sin (tau * hz * i / rate + 0.6)); }
                auto one = [&] (juce::Component& c, const juce::String& what, juce::Rectangle<int> part)
                {
                    const auto k = columns (shot (c, true), shot (c, false), part); int right = 0; for (auto& [at, v] : k.at) right += std::abs (v - region) < 0.5;
                    if (k.at.size() < 4 || right < (int) k.at.size() * 9 / 10) wrong.add (what + " at " + juce::String (juce::roundToInt (hz)) + " Hz: " + juce::String (right) + " of " + juce::String ((int) k.at.size()) + " columns");
                };
                fx::MultiMeter m; m.prepare (rate, 2); m.process (x); fx::Goniometer g (m); g.setSize (240, 240); for (int k = 0; k < 8; ++k) g.refresh(); one (g, "Phase Scope's trace", g.getLocalBounds()); g.lines = true; one (g, "its line", g.getLocalBounds()); g.mode = 1; one (g, "its stereo meter", g.getLocalBounds());
                auto core = std::make_shared<tonkori::meters::MeterCore>(); core->prepare (rate); core->wantScope = true; core->process (x, 0, x.getNumSamples());
                ui::Goniometer bridge; bridge.setSource (core); bridge.setSize (240, 270); for (int k = 0; k < 8; ++k) shot (bridge, true); one (bridge, "the meter bridge's trace", bridge.getLocalBounds().withTrimmedBottom (34));
            }
            // its spectrum: 31 columns, each in the colour of its third of an octave
            auto core = std::make_shared<tonkori::meters::MeterCore>(); core->prepare (rate); core->wantScope = true; juce::AudioBuffer<double> noise (2, 9600); juce::Random r (5); for (int c = 0; c < 2; ++c) for (int i = 0; i < 9600; ++i) noise.setSample (c, i, 0.2 * (r.nextDouble() * 2.0 - 1.0)); core->process (noise, 0, 9600);
            ui::SpectrumView bars; bars.setSource (core); bars.setSize (520, 200); bars.update(); if (const auto bad = rises (columns (shot (bars, true), shot (bars, false), bars.getLocalBounds()), 1.4, 5.0); bad.isNotEmpty()) wrong.add ("the meter bridge's spectrum: " + bad);
            check (wrong.isEmpty(), "Frequency colours: the goniometers' trace is in the colour of what sounds, and the meter bridge's thirds of an octave each in their own" + everyplugintest::list (wrong));
        }

        // ===== and quickly: a screen of a hundred clips, each on its track's ground, and an equalizer's window
        {
            sp::Inks inks; const auto t0 = juce::Time::getMillisecondCounterHiRes(); double furthest = 0.0;
            for (int k = 0; k < 100; ++k) for (int clip = 0; clip < 100; ++clip) { const auto ground = ui::colours::lane.overlaidWith (ui::colours::trackColour (clip).withAlpha (0.28f)); const auto& r = inks.on (ground, 2.2f); if (k == 0) furthest = std::max (furthest, (double) std::abs (sp::Inks::at (r, 3.3).getHue() - sp::regionOn (3.3, ground, 2.2f).getHue())); }
            const double clips = (juce::Time::getMillisecondCounterHiRes() - t0) / 100.0; const auto t1 = juce::Time::getMillisecondCounterHiRes();
            for (int k = 0; k < 100; ++k) { auto g = sp::octaves (0.0f, 900.0f, 20.0, 20000.0, ui::colours::bg, 0.5f); juce::ignoreUnused (g); } const double axis = (juce::Time::getMillisecondCounterHiRes() - t1) / 100.0;
            check (clips < 1.0 && axis < 2.0 && furthest < 0.02, "Frequency colours: worked out once for each ground (" + juce::String (clips, 3) + " ms for a hundred clips drawn again, " + juce::String (axis, 3) + " ms for a pitch axis)");
        }

        // ===== the waveforms: a file with nothing on its first two channels has its colour too; what is made for playing is forgotten again
        {
            const auto dir = root.getChildFile ("frequency-colours"); dir.createDirectory(); juce::WavAudioFormat wav; juce::AudioFormatManager fm; fm.registerBasicFormats();
            const auto f = dir.getChildFile ("six.wav"); f.deleteFile(); juce::AudioBuffer<float> b (6, (int) rate * 2); b.clear(); for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (4, i, (float) (0.2 * std::sin (tau * 250.0 * i / rate)));
            { std::unique_ptr<juce::OutputStream> os = f.createOutputStream(); if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (6).withBitsPerSample (24))) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
            sp::Analysis a; { std::unique_ptr<juce::AudioFormatReader> in (fm.createReaderFor (f)); sp::analyse (*in, a, {}); a.complete = true; } const auto* s = a.at (1.0); const double q = s != nullptr ? regionOf (sp::colourFor (*s, sp::Mode::comparisonics)) : -1.0;
            check (std::abs (q - 2.0) < 0.3, "Frequency colours: a six-channel recording with its sound on the fifth has that sound's colour (region " + juce::String (q, 1) + "; until now the first two channels alone were looked at)");
            dir.deleteRecursively();
        }
        if (auto* q = ui::findPalette (was)) ui::applyPalette (*q);
    }

    /** Letters past plain ASCII in the windows (30 Dec: a reversed clip's arrow, a stretched one's, and the dots in the fade editor were
        drawn as rubbish, being read letter by letter). In the source a text with such letters says that it is UTF-8. */
    static void letterTests()
    {
        juce::StringArray wrong; int files = 0; const juce::File src = juce::File (TONKORI_SOURCE_DIR).getChildFile ("src");
        // (these keep theirs as UTF-8 for the C++ library, or say so where they are drawn)
        const juce::StringArray apart { "src/llm/library/helper/main.cpp", "src/speech/Transcript.h", "src/speech/Recognizer.cpp", "src/music/ScorePdf.h", "src/ui/LicencesPanel.h", "src/ui/Mixer.cpp" };
        for (auto& f : src.findChildFiles (juce::File::findFiles, true, "*.h;*.cpp;*.inc;*.mm"))
        {
            const auto path = f.getRelativePathFrom (src.getParentDirectory()).replaceCharacter ('\\', '/'); if (path.startsWith ("src/vendor/") || apart.contains (path)) continue;
            juce::StringArray lines; lines.addLines (f.loadFileAsString()); ++files; bool comment = false;
            for (int n = 0; n < lines.size(); ++n)
            {
                const auto t = lines[n].toStdString(); bool in = false, odd = false; std::string code;
                for (size_t i = 0; i < t.size(); ++i)
                {
                    if (comment) { if (t.compare (i, 2, "*/") == 0) { comment = false; ++i; } continue; }
                    if (! in && t.compare (i, 2, "//") == 0) break;
                    if (! in && t.compare (i, 2, "/*") == 0) { comment = true; ++i; continue; }
                    code += t[i];
                    if (! in && t[i] == '\'') { while (++i < t.size() && t[i] != '\'') if (t[i] == '\\') ++i; continue; }
                    if (in && t[i] == '\\') { if (i + 2 < t.size() && t[i + 1] == 'x' && juce::CharacterFunctions::getHexDigitValue ((juce::juce_wchar) (unsigned char) t[i + 2]) >= 8 && i + 3 < t.size() && std::isxdigit ((unsigned char) t[i + 3])) odd = true; ++i; continue; }
                    if (t[i] == '"') in = ! in; else if (in && (unsigned char) t[i] > 127) odd = true;
                }
                if (odd && code.find ("UTF8") == std::string::npos && code.find ("utf8") == std::string::npos && code.find ("std::string") == std::string::npos && (n == 0 || (! lines[n - 1].contains ("UTF8") && ! lines[n - 1].contains ("utf8")))) wrong.add (path + ":" + juce::String (n + 1));
            }
        }
        check (files > 300 && wrong.isEmpty(), "Letters past ASCII: every text with one says it is UTF-8 (" + juce::String (files) + " files)" + everyplugintest::list (wrong, 4000));
        check (tonkori::mpe::isKnownController (juce::String::fromUTF8 ("Jou\xc3\xa9 Play")), "MPE: a controller is known by a name with an accent in it");
    }
}
