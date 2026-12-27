#include "Motion.h"
#include "Mixer.h"
#include "AutomationMenu.h"
#include "ui/ContextMenu.h"
#include "../model/Groups.h"
#include "../model/TrackSafe.h"
#include "../model/SoloModes.h"
#include "../model/LinkGroups.h"
#include "../model/ParamUndo.h"
#include "../model/AutoModes.h"
#include "../model/Bypass.h"
#include "Theme.h"
#include "PluginMenu.h"
#include "Material.h"
#include "DropLine.h"
#include "../engine/Power.h"
#include "LoudnessMeter.h"
#include "ProMeters.h"
#include "../model/Routing.h"
#include "Console.h"
#include "Logo.h"
#include "desk/DeskControls.h"
#include "desk/DeskMeters.h"
#include "desk/AzureDisplay.h"
#include "../model/PanLaw.h"

namespace tonkori::ui
{
//==============================================================================
/** Peak meter with hold and overload, fed by a Tracktion LevelMeasurer. */
class Meter : public juce::Component
{
public:
    ~Meter() override { detach(); }

    void attach (te::LevelMeasurer* m)
    {
        if (m == measurer) return;
        detach();
        measurer = m;
        if (measurer) measurer->addClient (client);
    }

    void detach()
    {
        if (measurer) measurer->removeClient (client);
        measurer = nullptr;
    }

    void update()
    {
        const auto now = juce::Time::getMillisecondCounter();
        for (int c = 0; c < 2; ++c)
        {
            const float db = measurer ? client.getAndClearAudioLevel (c).dB : -100.0f;
            level[c] = juce::jmax (db, level[c] - 1.2f);                 // ~36 dB/s fall at 30 Hz
            if (db >= hold[c] || now > holdUntil[c]) { hold[c] = db; holdUntil[c] = now + 1500; }
            if (db > -0.1f) clipped = true;
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (colours::bg);
        g.fillRoundedRectangle (r, 2.0f);

        auto clipLed = r.removeFromTop (5.0f);
        g.setColour (clipped ? colours::record : colours::line);
        g.fillRect (clipLed.reduced (1.0f, 0.0f));
        r.removeFromTop (2.0f);

        // Perforated, after the Tower of Winds' aluminum skin: each dot lit in its zone's colour
        // (warm ink up to the -18 dBFS reference, ochre to -3, vermilion above). The hold line is exact.
        const float w = (r.getWidth() - 1.0f) / 2.0f;
        const float pitch = 3.6f, rad = juce::jlimit (0.8f, 1.4f, w * 0.34f);
        for (int c = 0; c < 2; ++c)
        {
            auto bar = juce::Rectangle<float> (r.getX() + c * (w + 1.0f), r.getY(), w, r.getHeight());
            const float yLevel = dbToY (level[c], bar), cx = bar.getCentreX();
            for (float y = bar.getBottom() - rad - 0.5f; y > bar.getY() + rad; y -= pitch)
            {
                g.setColour (y >= yLevel ? colours::forLevel (yToDb (y, bar)) : colours::dotOff);
                g.fillEllipse (cx - rad, y - rad, rad * 2.0f, rad * 2.0f);
            }
            g.setColour (colours::text);
            g.fillRect (bar.getX(), dbToY (hold[c], bar), w, 1.5f);
        }
    }

    void mouseDown (const juce::MouseEvent&) override { clipped = false; }

private:
    te::LevelMeasurer* measurer = nullptr;
    te::LevelMeasurer::Client client;
    float level[2] = { -100.0f, -100.0f }, hold[2] = { -100.0f, -100.0f };
    juce::uint32 holdUntil[2] = { 0, 0 };
    bool clipped = false;

    static float dbToY (float db, juce::Rectangle<float> r)
    {
        // 0 dB at 6 % from the top, -60 dB at the bottom, gentle curve for resolution near 0.
        const float norm = juce::jlimit (0.0f, 1.0f, std::pow ((db + 60.0f) / 66.0f, 1.6f));
        return r.getBottom() - norm * r.getHeight();
    }

    static float yToDb (float y, juce::Rectangle<float> r)
    {
        const float norm = juce::jlimit (0.0f, 1.0f, (r.getBottom() - y) / r.getHeight());
        return std::pow (norm, 1.0f / 1.6f) * 66.0f - 60.0f;
    }
};

//==============================================================================
/** The master's VU: one needle behind glass (the louder side), with the standard's ballistics.
    The one instrument on the desk that is an object: a lit card in a window, nothing more. */
class VuWindow : public juce::Component, public juce::SettableTooltipClient
{
public:
    VuWindow()
    {
        setTooltip ("VU (the louder side). 0 VU is the reference level: View > Meter Scale > Reference Level");
        // Build 63: the needle moves on the display's own refresh, reading the VU's ballistics as the audio thread runs them
        vblank = std::make_unique<juce::VBlankAttachment> (this, [this] { update(); });
    }
    std::unique_ptr<juce::VBlankAttachment> vblank;

    void setSource (std::shared_ptr<tm::MeterCore> c, MeterHub* h) { core = std::move (c); hub = h; }

    void update()
    {
        float v = -40.0f;
        if (core != nullptr && hub != nullptr)
            v = juce::Decibels::gainToDecibels (juce::jmax (core->vu[0].load(), core->vu[1].load()), -60.0f) - hub->referenceDbfs;
        if (std::abs (v - vu) > 0.02f) { vu = v; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        auto window = getLocalBounds().toFloat().reduced (0.5f).withTrimmedBottom (1.0f);
        relief::well (g, window, 4.0f, juce::Colours::black);
        auto card = window.reduced (2.0f);
        // the card, lit from above (by day: paper; by night: a lamp behind it)
        const auto top = colours::lightTheme ? juce::Colour (0xfffbf8ef) : juce::Colour (0xffe9dfc6);
        const auto bottom = colours::lightTheme ? juce::Colour (0xffe9e4d6) : juce::Colour (0xffbfb292);
        g.setGradientFill (juce::ColourGradient (top, 0.0f, card.getY(), bottom, 0.0f, card.getBottom(), false));
        g.fillRoundedRectangle (card, 2.5f);

        g.saveState();
        g.reduceClipRegion (card.toNearestInt());
        const juce::Colour ink (0xff23221f), red (0xffc4432c);
        const juce::Point<float> pivot (card.getCentreX(), card.getBottom() + card.getHeight() * 0.40f);
        const float radius = card.getHeight() * 0.94f;
        auto angleFor = [] (float v)
        {
            // a VU's deflection follows the voltage, not the decibels
            const float lin = juce::Decibels::decibelsToGain (juce::jlimit (-24.0f, 3.6f, v));
            const float lo = juce::Decibels::decibelsToGain (-20.0f), hi = juce::Decibels::decibelsToGain (3.0f);
            return juce::jmap ((lin - lo) / (hi - lo), -0.62f, 0.62f);
        };
        auto at = [&] (float a, float rad) { return pivot + juce::Point<float> (std::sin (a) * rad, -std::cos (a) * rad); };

        juce::Path arc, hot;
        arc.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, angleFor (-20.0f), angleFor (0.0f), true);
        hot.addCentredArc (pivot.x, pivot.y, radius + 1.0f, radius + 1.0f, 0.0f, angleFor (0.0f), angleFor (3.0f), true);
        g.setColour (ink);
        g.strokePath (arc, juce::PathStrokeType (1.0f));
        g.setColour (red);
        g.strokePath (hot, juce::PathStrokeType (3.0f));
        const auto figures = juce::Font (juce::FontOptions (juce::Font::getDefaultSansSerifFontName(), juce::jlimit (7.0f, 9.5f, card.getHeight() * 0.15f), juce::Font::plain));
        g.setFont (figures);
        for (int v : { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 })
        {
            const float a = angleFor ((float) v);
            const bool major = v == -20 || v == -10 || v == -5 || v == 0 || v == 3;
            g.setColour (v > 0 ? red : ink);
            g.drawLine ({ at (a, radius), at (a, radius + (major ? 5.0f : 3.0f)) }, major ? 1.1f : 0.8f);
            if (major)
                g.drawText (juce::String (std::abs (v)), juce::Rectangle<float> (18.0f, 10.0f).withCentre (at (a, radius + 10.5f)), juce::Justification::centred);
        }
        g.setColour (ink.withAlpha (0.75f));
        g.setFont (figures.withHeight (figures.getHeight() + 1.0f));
        g.drawText ("VU", card.withTrimmedTop (card.getHeight() * 0.60f).withHeight (11.0f), juce::Justification::centred);

        // the needle and the shadow it throws on the card
        const float a = angleFor (vu);
        g.setColour (juce::Colours::black.withAlpha (0.16f));
        g.drawLine ({ at (a, radius * 0.2f).translated (1.5f, 1.5f), at (a, radius + 4.0f).translated (1.5f, 1.5f) }, 1.4f);
        g.setColour (juce::Colour (0xff161513));
        g.drawLine ({ at (a, radius * 0.2f), at (a, radius + 4.0f) }, 1.1f);
        g.restoreState();

        // the cover over the pivot, and the glass
        auto cover = card.withTop (card.getBottom() - card.getHeight() * 0.20f);
        g.setColour (juce::Colour (0xff1b1a18));
        g.fillRoundedRectangle (cover, 2.0f);
        g.fillRect (cover.withHeight (3.0f));
        if (relief::on())
        {
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.16f * relief::amount()), 0.0f, card.getY(),
                                                      juce::Colours::white.withAlpha (0.0f), 0.0f, card.getY() + card.getHeight() * 0.45f, false));
            g.fillRoundedRectangle (card, 2.5f);
            g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.30f * relief::amount()), 0.0f, card.getY(),
                                                      juce::Colours::black.withAlpha (0.0f), 0.0f, card.getY() + 5.0f, false));
            g.fillRoundedRectangle (card.withHeight (8.0f), 2.5f);           // the window's upper edge shades the card
        }
    }

private:
    std::shared_ptr<tm::MeterCore> core;
    MeterHub* hub = nullptr;
    float vu = -40.0f;
};

//==============================================================================
/** One send: bus name and level in a bar; drag sideways for level, double-click for 0 dB. */
class SendRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    SendRow (te::AuxSendPlugin& s, bool pre, juce::UndoManager& u) : send (&s), preFader (pre), um (u)
    {
        setTooltip ("Send to " + s.getBusName() + (pre ? " (pre-fader)" : " (post-fader)") + ". Drag: level, double-click: 0 dB, right-click: options");
    }

    std::function<void (const juce::MouseEvent&)> onRightClick;
    bool isDragging() const { return dragging; }

    void paint (juce::Graphics& g) override
    {
        if (send != nullptr && getProperties()["deskLook"])
        {
            desk::paintSend (g, getLocalBounds().toFloat(), { send->getBusName(), send->getGainDb(), preFader, send->isMute() }, desk::current());
            return;
        }
        auto r = getLocalBounds().toFloat().withTrimmedBottom (relief::on() ? 1.0f : 0.0f);
        relief::well (g, r, 2.5f, colours::bg.interpolatedWith (juce::Colours::black, colours::lightTheme ? 0.04f : 0.25f));
        if (send == nullptr) return;
        const float db = send->getGainDb();
        const float frac = juce::jlimit (0.0f, 1.0f, (float) (std::pow (juce::Decibels::decibelsToGain ((double) db), 0.25) / std::pow (2.0, 0.25)));
        g.setColour ((send->isMute() ? colours::textFaint : colours::warn).withAlpha (0.45f));
        g.fillRoundedRectangle (r.reduced (1.0f).withWidth ((r.getWidth() - 2.0f) * frac), 2.0f);
        // the level keeps its room on the right; the bus name fits in what is left (never under it)
        const auto level = send->isMute() ? juce::String ("mute") : (db <= -95.0f ? juce::String ("-inf") : juce::String (db, 1));
        auto area = getLocalBounds().reduced (4, 0);
        const auto valueFont = mono (9.5f);
        const int valueWidth = (int) std::ceil (juce::GlyphArrangement::getStringWidth (valueFont, level)) + 2;
        g.setFont (valueFont);
        g.setColour (colours::text);
        g.drawText (level, area.removeFromRight (valueWidth), juce::Justification::centredRight, false);
        area.removeFromRight (3);
        g.setFont (font (10.0f));
        g.drawFittedText (send->getBusName() + (preFader ? " pre" : ""), area, juce::Justification::centredLeft, 1, 0.75f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick (e); return; }
        um.beginNewTransaction ("Send level");
        startDb = send ? send->getGainDb() : 0.0f;
        dragging = true;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging || send == nullptr) return;
        const float scale = e.mods.isShiftDown() ? 0.05f : 0.25f;   // Shift: fine
        send->setGainDb (juce::jlimit (-96.0f, 6.0f, startDb + (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) * scale));
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override       { dragging = false; }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (send) { um.beginNewTransaction ("Send level"); send->setGainDb (0.0f); repaint(); } }

private:
    te::AuxSendPlugin* send;
    te::Plugin::Ptr keepAlive { send };      // declared after 'send' so it is initialised from it
    bool preFader, dragging = false;
    juce::UndoManager& um;
    float startDb = 0;
};

//==============================================================================
//==============================================================================
/** One module of a long strip (Classic Console): IN, the processor's name (its menu swaps it for any processor
    of the roster), and its main knobs in pairs, each pair a band in its pigment. */
class ConsoleModule : public juce::Component
{
public:
    ConsoleModule (ViewState& v, te::AudioTrack& t, console::Slot s) : vs (v), track (&t), slot (s)
    {
        in.setButtonText ("IN");
        in.setWantsKeyboardFocus (false);
        in.setTooltip ("Switch the module in or out");
        in.setColour (juce::TextButton::buttonOnColourId, s == console::Slot::eq ? console::pigment::ultramarine() : console::pigment::umber());
        in.onClick = [this] { toggleIn(); };
        addAndMakeVisible (in);
        name.setWantsKeyboardFocus (false);
        name.getProperties().set ("tkBay", true);
        name.onClick = [this] { showMenu(); };
        addAndMakeVisible (name);
        setComponentID (s == console::Slot::eq ? "console.eq" : "console.dyn");
        getProperties().set ("track", t.itemID.toString());
        update();
    }

    te::AudioTrack* getTrack() const { return dynamic_cast<te::AudioTrack*> (track.get()); }
    te::Plugin* plugin() const { auto* t = getTrack(); return t != nullptr ? console::moduleOf (*t, slot) : nullptr; }

    void update()
    {
        auto* p = plugin();
        juce::String sig;
        if (p != nullptr)
        {
            auto* ext = dynamic_cast<te::ExternalPlugin*> (p);
            sig = p->itemID.toString() + console::processorIdOf (*p) + (ext != nullptr && ext->getAudioPluginInstance() != nullptr ? "+" : "-");
        }
        if (sig != shownSig) { shownSig = sig; rebuild(); }
        // the knobs follow the parameters (automation, the plug-in's window, the Assistant), unless held
        for (int k = 0; k < knobs.size(); ++k)
            if (! knobs[k]->isMouseButtonDown())
                if (auto* rp = live (k))
                    if (std::abs (knobs[k]->getValue() - rp->getValue()) > 1.0e-6)
                        knobs[k]->setValue (rp->getValue(), juce::dontSendNotification);
        in.setVisible (p != nullptr);
        in.setToggleState (p != nullptr && ! tonkori::bypass::isBypassed (*p), juce::dontSendNotification);
        if (const bool on = p != nullptr && ! tonkori::bypass::isBypassed (*p); on != shownOn) { shownOn = on; repaint(); }
    }

    /** The module's height: its header, and with full its knobs. */
    int heightFor (bool full) const { return textRoom (18) + (full && ! knobs.isEmpty() ? 6 + ((knobs.size() + 1) / 2) * rowH() : 0); }
    void setFull (bool f) { full = f; for (auto* k : knobs) k->setVisible (full); resized(); repaint(); }

    void toggleIn()
    {
        if (auto* p = plugin())
        {
            tonkori::bypass::toggle (*p);                             // Build 71: the switch the effect's window shares
            update();
        }
    }

    /** Puts another processor of the roster in this slot (one undo step). */
    bool choose (const juce::String& id)
    {
        auto* t = getTrack();
        if (t == nullptr) return false;
        juce::String newName = id;
        for (auto& e : fx::catalogue()) if (e.info.id == id) newName = e.info.name;
        vs.edit.getUndoManager().beginNewTransaction ("Classic Console: " + console::slotTitle (slot) + " is now " + newName);
        const bool ok = console::swap (*t, slot, id) != nullptr;
        update();
        return ok;
    }

    juce::Slider* knob (const juce::String& id) { for (int i = 0; i < knobs.size(); ++i) if (knobIds[i] == id) return knobs[i]; return nullptr; }

    void resized() override
    {
        auto r = getLocalBounds();
        auto head = r.removeFromTop (textRoom (18));
        in.setBounds (head.removeFromLeft (26));
        head.removeFromLeft (3);
        name.setBounds (head);
        if (! full) return;
        r.removeFromTop (6);
        const int cw = r.getWidth() / 2, kh = rowH();
        for (int i = 0; i < knobs.size(); ++i)
        {
            const auto cell = juce::Rectangle<int> (r.getX() + (i % 2) * cw, r.getY() + (i / 2) * kh, cw, kh);
            knobs[i]->setBounds (cell.withHeight (kh - textRoom (10)).withSizeKeepingCentre (kh - textRoom (10), kh - textRoom (10)));
        }
    }

    void paint (juce::Graphics& g) override
    {
        if (! full) return;
        g.setFont (font (9.0f));
        for (int i = 0; i < knobs.size(); ++i)
        {
            const auto k = knobs[i]->getBounds();
            g.setColour (shownOn ? colours::textDim : colours::textFaint);
            g.drawFittedText (labels[i], juce::Rectangle<int> (k.getCentreX() - getWidth() / 4, k.getBottom() - 1, getWidth() / 2, textRoom (10)), juce::Justification::centredTop, 1, 0.8f);
        }
    }

private:
    ViewState& vs;
    te::Selectable::WeakRef track;
    const console::Slot slot;
    juce::TextButton in, name;
    juce::OwnedArray<juce::Slider> knobs;
    juce::StringArray knobIds, labels;
    juce::Array<int> paramIndex;                          // each knob's parameter, by its index in the plug-in
    te::Plugin* shownPlugin = nullptr;                    // what the knobs were made for: compared, never followed,
    te::EditItemID shownId;                               // so a module taken away (Undo, Remove) is never reached through them
    juce::AudioPluginInstance* shownInstance = nullptr;
    juce::String shownSig;
    bool shownOn = false, full = true;

    static int rowH() { return textRoom (27) + textRoom (10); }

    /** A knob's parameter, if the module the knobs were made for is still there with the same instance. The knobs
        hold no listener on the plug-in, so nothing of theirs outlives it. */
    juce::RangedAudioParameter* live (int k) const
    {
        auto* p = plugin();
        if (p == nullptr || p != shownPlugin || p->itemID != shownId || ! juce::isPositiveAndBelow (k, paramIndex.size())) return nullptr;
        auto* ext = dynamic_cast<te::ExternalPlugin*> (p);
        auto* inst = ext != nullptr ? ext->getAudioPluginInstance() : nullptr;
        if (inst == nullptr || inst != shownInstance) return nullptr;
        return dynamic_cast<juce::RangedAudioParameter*> (inst->getParameters()[paramIndex[k]]);
    }

    void rebuild()
    {
        knobs.clear();
        knobIds.clear(); labels.clear(); paramIndex.clear();
        auto* p = plugin();
        shownPlugin = p;
        shownId = p != nullptr ? p->itemID : te::EditItemID();
        name.setButtonText (p != nullptr ? p->getName() : "+ " + console::slotTitle (slot));
        name.setTooltip (p != nullptr ? "The " + console::slotTitle (slot) + " module: click for its window, or another processor in its place"
                                      : "Put an " + console::slotTitle (slot) + " processor in this slot");
        auto* ext = dynamic_cast<te::ExternalPlugin*> (p);
        auto* inst = ext != nullptr ? ext->getAudioPluginInstance() : nullptr;
        shownInstance = inst;
        if (inst != nullptr)
            for (auto& spec : console::knobsFor (console::processorIdOf (*p), inst))
                for (int i = 0; i < inst->getParameters().size(); ++i)
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (inst->getParameters()[i]); rp != nullptr && rp->getParameterID() == spec.id)
                    {
                        // the knob turns the parameter's normalised value; its text is the parameter's own
                        const int k = knobs.size();
                        auto* knob = knobs.add (new juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox));
                        knob->setRange (0.0, 1.0, 0.0);
                        knob->setValue (rp->getValue(), juce::dontSendNotification);
                        knob->getProperties().set ("tkBand", (juce::int64) spec.colour.getARGB());
                        knob->setPopupDisplayEnabled (true, true, getTopLevelComponent());
                        knob->setTooltip (rp->getName (40));
                        knob->setWantsKeyboardFocus (false);
                        knob->setDoubleClickReturnValue (true, rp->getDefaultValue());
                        knob->textFromValueFunction = [this, k] (double v) { if (auto* r = live (k)) return r->getText ((float) v, 24) + (r->getLabel().isNotEmpty() ? " " + r->getLabel() : juce::String()); return juce::String (v, 2); };
                        knob->onDragStart = [this, k] { if (auto* r = live (k)) r->beginChangeGesture(); };
                        knob->onDragEnd = [this, k] { if (auto* r = live (k)) r->endChangeGesture(); };
                        knob->onValueChange = [this, k] { if (auto* r = live (k)) r->setValueNotifyingHost ((float) knobs[k]->getValue()); };
                        knob->setComponentID ("console.knob." + spec.id);
                        addChildComponent (knob);
                        knob->setVisible (full);
                        knobIds.add (spec.id); labels.add (spec.label); paramIndex.add (i);
                    }
        resized();
        repaint();
        if (auto* strip = getParentComponent()) strip->resized();          // the strip makes room for the knobs it now has
    }

    void showMenu()
    {
        juce::PopupMenu m;
        auto* p = plugin();
        const juce::String current = p != nullptr ? console::processorIdOf (*p) : juce::String();
        if (p != nullptr)
        {
            m.addItem ("Open " + p->getName(), [pp = te::Plugin::Ptr (p)] { tonkori::ui::showPluginWindow (*pp); });
            m.addItem (! tonkori::bypass::isBypassed (*p) ? "Switch out" : "Switch in", [safe = juce::Component::SafePointer<ConsoleModule> (this)] { if (safe != nullptr) safe->toggleIn(); });
            m.addSeparator();
        }
        juce::PopupMenu others;
        std::map<juce::String, juce::PopupMenu> byCategory;
        const auto own = slot == console::Slot::eq ? juce::String ("EQ") : juce::String ("Dynamics");
        for (auto& c : console::choicesFor (slot))
        {
            auto pick = [safe = juce::Component::SafePointer<ConsoleModule> (this), id = c.id] { if (safe != nullptr) safe->choose (id); };
            if (c.category == own) m.addItem (juce::PopupMenu::Item (c.name).setTicked (c.id == current).setAction (pick));
            else byCategory[c.category].addItem (juce::PopupMenu::Item (c.name).setTicked (c.id == current).setAction (pick));
        }
        for (auto& [category, sub] : byCategory) others.addSubMenu (category, sub);
        m.addSubMenu ("Any processor", others);
        if (p != nullptr)
        {
            m.addSeparator();
            m.addItem ("Remove from this strip", [this, pp = te::Plugin::Ptr (p)]
            {
                vs.edit.getUndoManager().beginNewTransaction ("Classic Console: remove " + pp->getName());
                pp->deleteFromParent();
            });
        }
        tonkori::ui::showMenu ("mixer.module", m, juce::PopupMenu::Options().withTargetComponent (&name));
    }
};

class ChannelStrip : public juce::Component
{
public:
    ChannelStrip (ViewState& v, te::AudioTrack* t, int idx, bool onDesk = false) : vs (v), deskMode (onDesk), track (t), index (idx)
    {
        madeAsBus = t != nullptr && tonkori::routing::isBus (*t);
        // Build 63: the fader follows the volume on the display's own refresh, with a little weight when automation or
        // a remote moves it (about 60 ms, no overshoot); under your hand it is exact
        faderFrame = std::make_unique<juce::VBlankAttachment> (this, [this] (double now) { stepFader (now); });
        name.setFont (font (11.5f, true));
        name.setJustificationType (juce::Justification::centred);
        name.setColour (juce::Label::textColourId, colours::text);
        addAndMakeVisible (name);
        name.addMouseListener (this, false);
        name.setEditable (false, true, false);
        name.setTooltip ("Double-click to rename; right-click for the channel menu");
        name.onTextChange = [this] { if (track) { vs.edit.getUndoManager().beginNewTransaction ("Rename track"); track->setName (name.getText()); } };

        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        fader.setNormalisableRange (faderlaw::range());            // the Tonkori fader: 0 dB at three quarters of the travel
        fader.getProperties().set ("tkFader", t == nullptr ? "master" : tonkori::routing::isBus (*t) ? "bus" : "channel");
        fader.setDoubleClickReturnValue (true, 0.0);
        // a drag (or a double-click to 0 dB) is one undo step; a change from the menu is one too (the engine keeps the
        // level outside the undo history, so the move itself is recorded: model/ParamUndo.h)
        fader.onDragStart = [this]
        {
            vs.edit.getUndoManager().beginNewTransaction ("Fader");
            if (auto* vp = volumePlugin()) faderGesture.begin (*vp->volParam);
        };
        fader.onDragEnd = [this]
        {
            faderGesture.end (vs.edit.getUndoManager());
            noteLane (volumePlugin() != nullptr ? volumePlugin()->volParam.get() : nullptr);
        };
        fader.onValueChange = [this]
        {
            if (auto* vp = volumePlugin())
            {
                if (faderGesture.isActive()) vp->setVolumeDb ((float) fader.getValue());
                else tonkori::paramundo::set (*vp->volParam, levelPosition ((float) fader.getValue()), vs.edit.getUndoManager());
            }
        };
        addAndMakeVisible (fader);

        pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        pan.setRange (-1.0, 1.0, 0.01);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.onDragStart = [this]
        {
            vs.edit.getUndoManager().beginNewTransaction ("Pan");
            if (auto* vp = volumePlugin()) panGesture.begin (*vp->panParam);
        };
        pan.onDragEnd = [this]
        {
            panGesture.end (vs.edit.getUndoManager());
            noteLane (volumePlugin() != nullptr ? volumePlugin()->panParam.get() : nullptr);
        };
        pan.onValueChange = [this]
        {
            if (auto* vp = volumePlugin())
            {
                if (panGesture.isActive()) vp->setPan ((float) pan.getValue());
                else tonkori::paramundo::set (*vp->panParam, panPosition ((float) pan.getValue()), vs.edit.getUndoManager());
            }
        };
        addAndMakeVisible (pan);
        // right-click on the fader or the pan: the channel's menu (0 dB, centre, and the rest), not a jump to the click
        fader.onRightClick = pan.onRightClick = [this] (const juce::MouseEvent&) { showStripMenu(); };

        db.setFont (mono (10.5f));
        db.setJustificationType (juce::Justification::centred);
        db.setEditable (false, true, false);
        db.onTextChange = [this]
        {
            if (auto* vp = volumePlugin())
            {
                vs.edit.getUndoManager().beginNewTransaction ("Fader");
                tonkori::paramundo::set (*vp->volParam, levelPosition (db.getText().startsWithIgnoreCase ("-inf") ? -100.0f : juce::jlimit (-100.0f, 6.0f, db.getText().getFloatValue())),
                                         vs.edit.getUndoManager());
            }
        };
        db.setTooltip ("Double-click to type a level");
        addAndMakeVisible (db);
        addAndMakeVisible (meter);
        db.addMouseListener (this, false);
        meter.addMouseListener (this, false);

        if (track)
        {
            for (auto* b : { &mute, &solo, &arm })
            {
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (*b);
            }
            mute.setColour (juce::TextButton::buttonOnColourId, colours::warn.darker (0.2f));
            solo.setColour (juce::TextButton::buttonOnColourId, colours::accent);
            arm.setColour (juce::TextButton::buttonOnColourId, colours::record);
            mute.onClick = [this] { if (gone()) return; vs.edit.getUndoManager().beginNewTransaction ("Mute"); tonkori::links::toggleMute (*track); };
            solo.setTriggeredOnMouseDown (true);
            solo.onClick = [this] { if (gone()) return; tonkori::links::soloPress (*track); };
            solo.onStateChange = [this]
            {
                if (! gone() && tonkori::solo::mode (vs.edit) == tonkori::solo::Mode::momentary && ! solo.isDown() && track->isSolo (false))
                    tonkori::links::soloRelease (*track);
            };
            arm.onClick = [this]
            {
                if (gone()) return;
                vs.edit.getUndoManager().beginNewTransaction ("Record arm");
                tonkori::links::toggleArm (*track);       // record safe and locked arms stay as they are
            };
            if (tonkori::routing::isBus (*track)) arm.setVisible (false);

            addSend.setButtonText ("+ send");
            addSend.setTooltip ("Send to a bus or to another track (pre- or post-fader)");
            addSend.setWantsKeyboardFocus (false);
            addSend.onClick = [this] { showAddSendMenu(); };
            addAndMakeVisible (addSend);

            output.setWantsKeyboardFocus (false);
            output.setTooltip ("Output: master, a bus (subgroup) or hardware outputs");
            output.onClick = [this] { showOutputMenu(); };
            addAndMakeVisible (output);
        }

        addInsert.setButtonText ("+");
        addInsert.setTooltip ("Add insert");
        addInsert.setComponentID (track ? "mixer.addInsert" : "mixer.addInsert.master");
        addInsert.setWantsKeyboardFocus (false);
        addInsert.onClick = [this]
        {
            if (gone()) return;
            auto add = [safe = Safe (this)]
            {
                if (safe == nullptr || safe->gone()) return;
                if (safe->track) showAddPluginMenu (*safe->track, &safe->addInsert, safe->rebuildLater());
                else showAddMasterPluginMenu (safe->vs.edit, &safe->addInsert, safe->rebuildLater());
            };
            if (hiddenInserts > 0) showInsertListMenu (currentPlugins(), &addInsert, add, rebuildLater());      // a short mixer: all of them, and Add
            else add();
        };
        addAndMakeVisible (addInsert);

        if (track == nullptr && vs.loudness != nullptr && ! deskMode)           // the desk shows the master's loudness in its Control Room
        {
            loudness = std::make_unique<LoudnessMeter> (*vs.loudness, true);
            addAndMakeVisible (*loudness);
        }
        if (track == nullptr && ! deskMode)
        {
            vu = std::make_unique<VuWindow>();
            addAndMakeVisible (*vu);
        }
        // empty bays and read-outs are apertures in the plate, not keys standing on it
        for (auto* b : { &addInsert, &addSend, &output }) b->getProperties().set ("tkBay", true);
        name.setInterceptsMouseClicks (true, true);

        if (vs.consoleView && track != nullptr && ! deskMode)
        {
            console = true;
            eqModule = std::make_unique<ConsoleModule> (vs, *track, console::Slot::eq);
            dynModule = std::make_unique<ConsoleModule> (vs, *track, console::Slot::dyn);
            addAndMakeVisible (*eqModule);
            addAndMakeVisible (*dynModule);
        }

        if (deskMode) setUpDesk();
        rebuildInserts();
        update();
    }

    ~ChannelStrip() override
    {
        for (juce::Component* c : deskParts()) c->setLookAndFeel (nullptr);
    }

    te::AudioTrack* getTrack() const { return track; }
    /** Its track was a bus when the strip was made and is shown as a track now, or the other way round. */
    bool isOfTheOtherKind() const { return ! gone() && track && tonkori::routing::isBus (*track) != madeAsBus; }
    bool isConsole() const { return console; }
    ConsoleModule* module (console::Slot s) const { return s == console::Slot::eq ? eqModule.get() : dynModule.get(); }
    juce::Rectangle<int> faderBounds() const { return fader.getBounds(); }

    int numInserts() const { return inserts.size(); }
    int numSends() const   { return sendSliders.size(); }
    /** Rows to keep for inserts and sends (the fullest strip's), so sections align across strips. */
    void setRows (int insertsToKeep, int sendsToKeep)
    {
        if (insertsToKeep == insertRows && sendsToKeep == sendRows) return;
        insertRows = insertsToKeep; sendRows = sendsToKeep;
        resized();
        repaint();
    }

    void update()
    {
        if (gone()) return;                       // deleted: the mixer replaces this strip on its next tick
        if (track) name.setText (track->getName(), juce::dontSendNotification);
        else name.setText ("MASTER", juce::dontSendNotification);

        if (auto* vp = volumePlugin())
        {
            // the fader itself follows on its own frames (stepFader)
            if (! pan.isMouseButtonDown()) pan.setValue (vp->getPan(), juce::dontSendNotification);
            if (! db.isBeingEdited()) db.setText (vp->getVolumeDb() <= -95.0f ? juce::String ("-inf") : juce::String (vp->getVolumeDb(), 1), juce::dontSendNotification);
        }

        if (track)
        {
            mute.setToggleState (track->isMuted (false), juce::dontSendNotification);
            solo.setToggleState (tonkori::solo::isLit (*track), juce::dontSendNotification);
            bool armed = false;
            for (auto* in : vs.edit.getEditInputDevices().getDevicesForTargetTrack (*track)) armed = armed || in->isRecordingEnabled (track->itemID);
            arm.setToggleState (armed, juce::dontSendNotification);
            if (auto* lm = track->getLevelMeterPlugin())
                meter.setSource (vs.meters ? vs.meters->coreFor (&lm->measurer, false) : nullptr, vs.meters);
            else
                meter.setSource (nullptr, vs.meters);
        }
        else if (auto* ctx = vs.edit.getCurrentPlaybackContext())
        {
            auto core = vs.meters ? vs.meters->coreFor (&ctx->masterLevels, true) : nullptr;
            meter.setSource (core, vs.meters);
            if (vu) vu->setSource (core, vs.meters);         // the needle moves on its own frames
        }
        if (const auto ink = colours::onFill (scribbleColour()); name.findColour (juce::Label::textColourId) != ink)
            name.setColour (juce::Label::textColourId, ink);

        if (pluginSignature() != shownSignature) rebuildInserts();
        else for (auto* sl : inserts) sl->update();          // bypass and open window, as they change
        if (const bool f = track && tonkori::power::isFrozen (*track); f != shownFrozen) { shownFrozen = f; repaint(); }
        if (track)
        {
            if (sendSignature() != shownSends) rebuildSends();
            for (auto* sr : sendSliders) if (! sr->isDragging()) sr->repaint();
            output.setButtonText ("> " + tonkori::routing::currentDestination (*track));
        }
        // the meter moves on its own frames (Build 63); on the desk, its meters have their own (Build 67)
        if (eqModule) eqModule->update();
        if (dynModule) dynModule->update();
        if (deskMode) updateDesk();
    }

    void paint (juce::Graphics& g) override
    {
        if (deskMode) { if (! gone()) paintDesk (g); return; }
        if (gone()) { g.fillAll (colours::panel); return; }
        const bool sel = track && vs.selection.isSelected (track);
        const bool bus = track && tonkori::routing::isBus (*track);
        const float W = (float) getWidth(), H = (float) getHeight();
        material::fill (g, *this, getLocalBounds(), bus ? colours::panel.interpolatedWith (colours::warn, 0.035f) : colours::panel, colours::schemeName);
        if (sel) { g.setColour (colours::selection); g.fillRect (getLocalBounds()); }            // the selection is light on the plate
        if (relief::on())
        {
            // the plate itself: lit along its top and its left edge, turning away towards the right
            g.setColour (relief::lit (0.8f)); g.fillRect (0.0f, 0.0f, W, 1.0f);
            g.setGradientFill (juce::ColourGradient (relief::lit (0.55f), 0.0f, 0.0f, relief::lit (0.0f), 7.0f, 0.0f, false));
            g.fillRect (0.0f, 0.0f, 7.0f, H);
            g.setGradientFill (juce::ColourGradient (relief::shade (0.0f), W - 9.0f, 0.0f, relief::shade (0.30f), W, 0.0f, false));
            g.fillRect (W - 9.0f, 0.0f, 9.0f, H);
        }

        // the scribble strip: a band of the track's colour let into the plate, its name written on it
        // (on a long strip it sits by the fader, where the eye is while riding it; a narrow band of the colour stays on top)
        const auto strip = scribble.toFloat();
        relief::well (g, strip, 3.0f, scribbleColour());
        if (console) relief::well (g, topBand.toFloat(), 2.5f, scribbleColour());
        if (track && tonkori::power::isFrozen (*track))
        {
            g.setColour (colours::lightEdge.withAlpha (0.95f));          // frozen: a cold line under the name
            g.fillRect (strip.getX() + 3.0f, strip.getBottom() - 2.0f, strip.getWidth() - 6.0f, 2.0f);
        }

        // parts meet at shadow joints
        for (int y : joints) relief::jointH (g, 6.0f, (float) y, W - 12.0f);

        // the level, in a small window under the fader
        if (relief::on() && ! readout.isEmpty())
            relief::well (g, readout.toFloat().withTrimmedBottom (1.0f), 3.0f, colours::lightTheme ? colours::bg.interpolatedWith (juce::Colours::black, 0.04f) : juce::Colour (0xff0b0b0a));

        // the fader's scale, printed on the plate beside its slot (figures below 0 are cuts)
        if (fader.isVisible() && scale.getWidth() > 6)
        {
            struct Mark { double db; const char* text; };
            // the figures a console prints beside its fader: the law's own steps, and the bottom, -inf
            static const Mark marks[] { { 6.0, "6" }, { 0.0, "0" }, { -10.0, "10" }, { -20.0, "20" }, { -30.0, "30" }, { -40.0, "40" }, { -60.0, "60" }, { -96.0, "\xe2\x88\x9e" } };
            const auto f = mono (8.5f / textScale * juce::jmin (1.15f, textScale));
            g.setFont (f);
            const float right = (float) scale.getRight();
            float lastFigure = -100.0f;
            const bool roomy = fader.getHeight() > 170;
            for (auto& m : marks)
            {
                const float y = (float) fader.getY() + (float) fader.getPositionOfValue (m.db);
                const bool unity = m.db == 0.0;
                g.setColour (unity ? colours::text : colours::textFaint);
                g.fillRect (right - (unity ? 6.0f : 4.0f), y - 0.5f, unity ? 6.0f : 4.0f, unity ? 1.5f : 1.0f);
                if (! unity && (y - lastFigure < 12.0f || ! roomy && m.db != -10.0 && m.db != -30.0)) continue;     // a short fader keeps 0, 10, 30
                lastFigure = y;
                g.drawText (juce::String (juce::CharPointer_UTF8 (m.text)), juce::Rectangle<float> ((float) scale.getX(), y - 6.0f, (float) scale.getWidth() - 7.0f, 12.0f),
                            juce::Justification::centredRight, false);
            }
            if (roomy)
            for (double db : { 3.0, -5.0, -15.0, -25.0, -50.0 })       // unnumbered ticks between
            {
                g.setColour (colours::textFaint.withMultipliedAlpha (0.6f));
                g.fillRect (right - 2.5f, (float) fader.getY() + (float) fader.getPositionOfValue (db) - 0.5f, 2.5f, 1.0f);
            }
        }

        // strips meet at a shadow joint; its width keeps an ondulatoire rhythm (La Tourette's glazing)
        const float w = track ? material::mullionWeight (index) : 1.0f;
        relief::jointV (g, W - (w >= 1.0f ? 2.0f : 1.0f), 0.0f, H, w >= 1.0f ? 2.0f : 1.0f);
    }

    /** The colour of the strip's name band: the track's colour, ochre for a bus, ink-grey for the master. */
    juce::Colour scribbleColour() const
    {
        if (gone() || ! track) return colours::panel.interpolatedWith (colours::text, colours::lightTheme ? 0.80f : 0.72f);
        if (tonkori::routing::isBus (*track)) return colours::warn;
        // by its place among all the tracks, as the timeline draws it (a folded group changes no one's colour)
        return colours::trackColourFor (track->getColour(), (int) track->state.getProperty ("tkColourSlot", -1),
                                        juce::jmax (0, te::getAudioTracks (vs.edit).indexOf (dynamic_cast<te::AudioTrack*> (track.get()))));
    }

    void mouseDown (const juce::MouseEvent&) override { if (track) { vs.selection.selectOnly (track); vs.trackFocus = true; } }

    /** For the robot: which track a strip shows, by its ID. */
    void tagForRobot() { if (track) { setComponentID ("mixer.strip"); getProperties().set ("track", track->itemID.toString()); } }

    // drag a strip (by its name or its background) sideways: the track moves there on release,
    // in the Arrangement too
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! track || gone() || e.mods.isPopupMenu()) return;
        if (e.eventComponent != this && e.eventComponent != &name) return;
        if (reorder.active || std::abs (e.getDistanceFromDragStartX()) > 8)
        {
            reorder.update (*this, e.getEventRelativeTo (this), false);
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        }
    }

    void finishReorder()
    {
        const int to = reorder.finish (*this);
        setMouseCursor (juce::MouseCursor::NormalCursor);
        if (to < 0 || ! track || gone()) return;
        te::AudioTrack::Ptr keep (track.get());
        auto& edit = vs.edit;
        edit.getUndoManager().beginNewTransaction ("Move track");
        if (tonkori::trackorder::moveToIndex (edit, *keep, tonkori::groups::indexForDrop (edit, *keep, to)) || tonkori::groups::groupOf (*keep) != nullptr)
        {
            tonkori::groups::afterMove (edit, *keep);            // a group brings its tracks; a track dropped among a group's joins it
            tonkori::safety::note ("Move track " + keep->getName() + " to position " + juce::String (to + 1) + " (mixer)");
        }
        // this strip is replaced on the mixer's next tick: nothing after this touches it
    }

    void resized() override
    {
        if (deskMode) { resizedDesk(); return; }
        if (console) { resizedLong(); return; }
        auto r = getLocalBounds().reduced (6, 5);
        joints.clear();
        scribble = r.removeFromTop (textRoom (20));
        name.setBounds (scribble.reduced (3, 1));
        r.removeFromTop (6);

        // The fader comes first: it keeps at least faderMin. What is left above it goes to the
        // sections, in this order: inserts, then sends and output (the master: its VU, then its
        // loudness figures). A short mixer (docked) shows fewer insert rows and says how many more.
        const int slotH = textRoom (18), rowH = textRoom (16), faderMin = 124;
        const int buttonsH = track ? textRoom (22) + 4 : 0;
        const int below = 42 + 4 + buttonsH + textRoom (16) + 2 + 4 + faderMin;
        int budget = r.getHeight() - below;

        const int rowsWanted = juce::jmax (insertRows, inserts.size()) + 1;                // the inserts and the empty bay
        const int vuH = vu ? juce::jmin (64, juce::roundToInt (r.getWidth() * 0.6f)) + 6 : 0;
        const int lowerH = track ? (juce::jmax (sendRows, sendSliders.size()) + 1) * (rowH + 2) + 3 + rowH + 5
                                 : (loudness ? textRoom (56) + 5 : 0);
        const bool showVu = vu && budget >= vuH + (slotH + 2) + 5;
        if (showVu) budget -= vuH;
        int rows = juce::jlimit (1, rowsWanted, (budget - 5) / (slotH + 2));
        const bool showLower = lowerH > 0 && budget - 5 - rowsWanted * (slotH + 2) >= lowerH;
        if (showLower) rows = rowsWanted;

        if (vu) vu->setVisible (showVu);
        if (showVu) { vu->setBounds (r.removeFromTop (vuH - 6)); r.removeFromTop (6); }

        // inserts: as many as fit above the bay; the bay says how many it holds back
        const int shownInserts = juce::jmin (inserts.size(), rows - 1);
        hiddenInserts = inserts.size() - shownInserts;
        for (int i = 0; i < inserts.size(); ++i)
        {
            inserts[i]->setVisible (i < shownInserts);
            if (i < shownInserts) { inserts[i]->setBounds (r.removeFromTop (slotH)); r.removeFromTop (2); }
        }
        addInsert.setButtonText (hiddenInserts > 0 ? juce::String (hiddenInserts) + " more" + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")) : juce::String ("+"));
        addInsert.setTooltip (hiddenInserts > 0 ? "The other inserts on this channel, and Add (a taller mixer shows them all)" : "Add insert");
        addInsert.setBounds (r.removeFromTop (slotH));
        r.removeFromTop (juce::jmax (0, rows - 1 - shownInserts) * (slotH + 2));
        r.removeFromTop (5);
        joints.add (r.getY() - 3);

        for (auto* sl : sendSliders) sl->setVisible (showLower);
        addSend.setVisible (track && showLower);
        output.setVisible (track && showLower);
        if (loudness) loudness->setVisible (showLower);
        if (showLower)
        {
            if (track)
            {
                for (auto* sl : sendSliders) { sl->setBounds (r.removeFromTop (rowH)); r.removeFromTop (2); }
                addSend.setBounds (r.removeFromTop (rowH));
                r.removeFromTop (juce::jmax (0, sendRows - sendSliders.size()) * (rowH + 2));
                r.removeFromTop (3);
                output.setBounds (r.removeFromTop (rowH));
                r.removeFromTop (5);
            }
            else if (loudness)
            {
                loudness->setBounds (r.removeFromTop (textRoom (56)));
                r.removeFromTop (5);
            }
            joints.add (r.getY() - 3);
        }

        auto panRow = r.removeFromTop (38);
        pan.setBounds (panRow.withSizeKeepingCentre (38, 38));
        r.removeFromTop (4);
        joints.add (r.getY() - 3);

        if (track)
        {
            auto buttons = r.removeFromBottom (textRoom (22));
            const int bw = (buttons.getWidth() - 4) / 3;
            mute.setBounds (buttons.removeFromLeft (bw)); buttons.removeFromLeft (2);
            solo.setBounds (buttons.removeFromLeft (bw)); buttons.removeFromLeft (2);
            arm.setBounds (buttons);
            r.removeFromBottom (4);
        }
        readout = r.removeFromBottom (textRoom (16)).reduced (juce::jmax (0, (r.getWidth() - 52) / 2), 0);
        db.setBounds (readout);
        r.removeFromBottom (2);
        r.removeFromTop (4);
        meter.setBounds (r.removeFromRight (track ? 14 : 22).reduced (0, 2));
        r.removeFromRight (3);
        scale = r.removeFromLeft (juce::roundToInt (15.0f * juce::jmin (1.15f, textScale)));
        fader.setBounds (r);
    }

    /** How tall a long strip is with every part shown: the modules with their knobs, every insert and send row, the
        output, pan, and the fader at its minimum length. The mixer makes its strips at least this tall and scrolls
        when it is shorter (the owner, 14 Dec: the long channels expose their knobs, always). */
    int longHeightNeeded() const
    {
        if (! console) return 0;
        const int slotH = textRoom (18), rowH = textRoom (16), faderMin = 190;
        const int bottomH = textRoom (22) + 4 + textRoom (20) + 4 + textRoom (16) + 2 + 4;
        const int modules = eqModule->heightFor (true) + 7 + dynModule->heightFor (true) + 7;
        const int rowsWanted = juce::jmax (insertRows, inserts.size()) + 1;
        const int lowerH = (juce::jmax (sendRows, sendSliders.size()) + 1) * (rowH + 2) + 3 + rowH + 5;
        return 10 + 6 + 7 + modules + 5 + rowsWanted * (slotH + 2) + lowerH + (38 + 4) + bottomH + faderMin;
    }

    /** A long strip: its colour on top, the EQ and dynamics modules with their knobs, inserts, sends and output, pan;
        then the long fader with its meter and scale, the level, the name on its scribble strip, and M, S, R. The
        modules always show their knobs; the mixer gives the strip the height it needs (longHeightNeeded). */
    void resizedLong()
    {
        auto r = getLocalBounds().reduced (6, 5);
        joints.clear();
        topBand = r.removeFromTop (6);
        r.removeFromTop (7);
        const int slotH = textRoom (18), rowH = textRoom (16), faderMin = 190;
        const int bottomH = textRoom (22) + 4 + textRoom (20) + 4 + textRoom (16) + 2 + 4;
        int budget = r.getHeight() - bottomH - faderMin - (38 + 4);
        const int lowerH = (juce::jmax (sendRows, sendSliders.size()) + 1) * (rowH + 2) + 3 + rowH + 5;
        const bool full = true;
        eqModule->setFull (full);
        dynModule->setFull (full);
        for (auto* m : { eqModule.get(), dynModule.get() })
        {
            const int h = m->heightFor (full);
            m->setBounds (r.removeFromTop (h));
            r.removeFromTop (7);
            joints.add (r.getY() - 4);
            budget -= h + 7;
        }

        const int rowsWanted = juce::jmax (insertRows, inserts.size()) + 1;
        int rows = juce::jlimit (1, rowsWanted, (budget - 5) / (slotH + 2));
        const bool showLower = budget - 5 - rowsWanted * (slotH + 2) >= lowerH;
        if (showLower) rows = rowsWanted;
        const int shownInserts = juce::jmin (inserts.size(), rows - 1);
        hiddenInserts = inserts.size() - shownInserts;
        for (int i = 0; i < inserts.size(); ++i)
        {
            inserts[i]->setVisible (i < shownInserts);
            if (i < shownInserts) { inserts[i]->setBounds (r.removeFromTop (slotH)); r.removeFromTop (2); }
        }
        addInsert.setButtonText (hiddenInserts > 0 ? juce::String (hiddenInserts) + " more" + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")) : juce::String ("+"));
        addInsert.setBounds (r.removeFromTop (slotH));
        r.removeFromTop (juce::jmax (0, rows - 1 - shownInserts) * (slotH + 2));
        r.removeFromTop (5);
        joints.add (r.getY() - 3);

        for (auto* sl : sendSliders) sl->setVisible (showLower);
        addSend.setVisible (showLower);
        output.setVisible (showLower);
        if (showLower)
        {
            for (auto* sl : sendSliders) { sl->setBounds (r.removeFromTop (rowH)); r.removeFromTop (2); }
            addSend.setBounds (r.removeFromTop (rowH));
            r.removeFromTop (juce::jmax (0, sendRows - sendSliders.size()) * (rowH + 2));
            r.removeFromTop (3);
            output.setBounds (r.removeFromTop (rowH));
            r.removeFromTop (5);
            joints.add (r.getY() - 3);
        }

        auto panRow = r.removeFromTop (38);
        pan.setBounds (panRow.withSizeKeepingCentre (38, 38));
        r.removeFromTop (4);
        joints.add (r.getY() - 3);

        auto buttons = r.removeFromBottom (textRoom (22));
        const int bw = (buttons.getWidth() - 4) / 3;
        mute.setBounds (buttons.removeFromLeft (bw)); buttons.removeFromLeft (2);
        solo.setBounds (buttons.removeFromLeft (bw)); buttons.removeFromLeft (2);
        arm.setBounds (buttons);
        r.removeFromBottom (4);
        scribble = r.removeFromBottom (textRoom (20));
        name.setBounds (scribble.reduced (3, 1));
        r.removeFromBottom (4);
        readout = r.removeFromBottom (textRoom (16)).reduced (juce::jmax (0, (r.getWidth() - 56) / 2), 0);
        db.setBounds (readout);
        r.removeFromBottom (2);
        r.removeFromTop (2);
        meter.setBounds (r.removeFromRight (16).reduced (0, 2));
        r.removeFromRight (3);
        scale = r.removeFromLeft (juce::roundToInt (17.0f * juce::jmin (1.15f, textScale)));
        fader.setBounds (r);
    }

private:
    ViewState& vs;
    const bool deskMode;                      // the desk (Build 67): parts laid out and drawn by desk/DeskLook.h
    using Safe = juce::Component::SafePointer<ChannelStrip>;
    bool console = false;
    std::unique_ptr<ConsoleModule> eqModule, dynModule;
    juce::Rectangle<int> topBand;

    /** Rebuilds the insert slots later, if this strip is still there (menus call it after closing). */
    std::function<void()> rebuildLater()
    {
        return [safe = Safe (this)] { if (safe != nullptr && ! safe->gone()) safe->rebuildInserts(); };
    }

    /** The strip's track, held weakly: a track deleted (by an edit, undo, or a new session) reads as
        null at once, while the mixer only rebuilds on its next tick. Null also means the master
        strip, so every path that would fall through to the master checks gone() first. */
    struct TrackHandle
    {
        explicit TrackHandle (te::AudioTrack* t) : ref (t), master (t == nullptr) {}
        te::AudioTrack* get() const { return master ? nullptr : dynamic_cast<te::AudioTrack*> (ref.get()); }
        operator te::AudioTrack*() const { return get(); }
        te::AudioTrack* operator->() const { return get(); }
        te::AudioTrack& operator*() const { return *get(); }
        te::Selectable::WeakRef ref;
        const bool master;
    };
    TrackHandle track;
    int index;
    tonkori::ui::ReorderDrag<ChannelStrip> reorder;
    bool shownFrozen = false;
    std::unique_ptr<VuWindow> vu;
    int insertRows = 0, sendRows = 0, hiddenInserts = 0;
    juce::Rectangle<int> scribble, scale, readout;
    juce::Array<int> joints;

    bool gone() const { return ! track.master && track.get() == nullptr; }
    bool madeAsBus = false;

public:
    /** Hidden, a strip lets go of the inserts and sends that have left its track. It holds them otherwise (a slot
        keeps its plug-in), and a plug-in that was removed would stay loaded, its helper process running, behind
        a mixer nobody sees. Shown again, the strip finds its slots out of date and makes them anew. */
    void letGoOfRemoved()
    {
        if (pluginSignature() != shownSignature) { inserts.clear(); shownSignature = "?"; }
        if (sendSignature() != shownSends) { sendSliders.clear(); shownSends = "?"; }
    }

    //==============================================================================
    // The desk (Build 67): the strip's anatomy from desk::layoutStrip, drawn by the painters in desk/DeskLook.h. Its
    // controls are the classic strip's own (fader, pan, buttons, insert slots, sends), given an invisible look and
    // laid over the parts the strip draws, so every menu, gesture and undo step stays as it was.

    bool isDesk() const { return deskMode; }

    /** What kind of strip this is on the desk: a track (and its input), a bus, the main output. */
    desk::StripKind deskKind() const
    {
        if (! track) return desk::StripKind::output;
        return tonkori::routing::isBus (*track) ? desk::StripKind::bus : desk::StripKind::track;
    }

    /** Folded to its meter: kept with the track (a view setting: no undo step); the main output's in the settings. */
    bool isFolded() const
    {
        if (gone()) return false;
        if (track) return (bool) track->state.getProperty ("tkDeskFolded", false);
        return vs.edit.engine.getPropertyStorage().getPropertiesFile().getBoolValue ("tkDeskMainFolded", false);
    }

    void setFolded (bool f)
    {
        if (gone()) return;
        if (track) track->state.setProperty ("tkDeskFolded", f, nullptr);
        else vs.edit.engine.getPropertyStorage().getPropertiesFile().setValue ("tkDeskMainFolded", f);
        if (onFoldChanged) onFoldChanged();
    }
    std::function<void()> onFoldChanged;

    void setDeskSpec (const desk::StripSpec& s)
    {
        if (s == spec && ! geo.parts.empty()) return;
        spec = s;
        resized();
        repaint();
    }
    const desk::StripSpec& deskSpec() const { return spec; }
    const desk::StripGeometry& deskGeometry() const { return geo; }
    desk::MeterView& getMeterView() { return meterView; }
    const desk::StripModel& deskModel() const { return model; }

private:
    desk::StripModel model;
    desk::StripSpec spec;
    desk::StripGeometry geo;
    juce::String modelSignature;
    desk::MeterView meterView;
    juce::TextButton monitorBtn { "I" }, foldBtn;

    std::vector<juce::Component*> deskParts() { return { &fader, &pan, &mute, &solo, &arm, &monitorBtn, &addInsert, &output, &foldBtn, &name, &db }; }

    void setUpDesk()
    {
        for (juce::Component* c : deskParts()) c->setLookAndFeel (&desk::InvisibleLook::get());
        meter.setVisible (false);
        addSend.setVisible (false);
        desk::markStrip (*this);

        fader.setSliderSnapsToMousePosition (false);
        fader.shiftFineStep = 0.05;
        fader.setDoubleClickReturnValue (true, 0.0, juce::ModifierKeys::commandModifier);
        fader.setTooltip ("Drag the cap; Shift-drag: 0.05 dB a step; double-click or Command-click: 0 dB. Double-click the level under it to type one");
        pan.setDoubleClickReturnValue (true, 0.0, juce::ModifierKeys::commandModifier);
        pan.setTooltip ("Pan: drag up or down; double-click or Command-click: centre");
        // the cap and the arc follow the hand at once, not on the next refresh
        auto faderMoved = fader.onValueChange;
        fader.onValueChange = [this, faderMoved]
        {
            if (faderMoved) faderMoved();
            model.faderDb = fader.getValue();
            model.levelText = desk::formatDb (model.faderDb);
            repaint (geo.part ("fader").getUnion (geo.part ("readouts")));
        };
        auto panMoved = pan.onValueChange;
        pan.onValueChange = [this, panMoved]
        {
            if (panMoved) panMoved();
            model.pan = (float) pan.getValue();
            repaint (geo.part ("pan"));
        };
        db.onTextChange = [this]
        {
            if (auto* vp = volumePlugin())
            {
                vs.edit.getUndoManager().beginNewTransaction ("Fader");
                tonkori::paramundo::set (*vp->volParam, levelPosition ((float) desk::parseLevel (db.getText())), vs.edit.getUndoManager());
            }
        };

        addAndMakeVisible (meterView);
        meterView.addMouseListener (this, false);
        meterView.onFiguresChanged = [this] { repaint (geo.part ("readouts")); };

        monitorBtn.setComponentID ("mixer.monitor");
        monitorBtn.setWantsKeyboardFocus (false);
        monitorBtn.setTooltip ("Input monitoring: automatic, on, off (with an input chosen in the track's header)");
        monitorBtn.onClick = [this] { cycleMonitor(); };
        if (deskKind() == desk::StripKind::track) addAndMakeVisible (monitorBtn);

        foldBtn.setComponentID ("mixer.fold");
        foldBtn.setWantsKeyboardFocus (false);
        foldBtn.setTooltip ("Fold the strip to its meter; click again to open it");
        foldBtn.onClick = [this] { setFolded (! isFolded()); };
        addAndMakeVisible (foldBtn);

        output.setTooltip ("Where this strip goes: click to choose");
        if (! track) output.setVisible (false);
        spec.kind = deskKind();
        spec.recordable = spec.kind == desk::StripKind::track;
        spec.pan = spec.pills = spec.kind != desk::StripKind::output;
        if (spec.kind != desk::StripKind::track) arm.setVisible (false);
        if (spec.kind == desk::StripKind::output) { mute.setVisible (false); solo.setVisible (false); pan.setVisible (false); }
    }

    void cycleMonitor()
    {
        if (gone() || ! track) return;
        auto ins = vs.edit.getEditInputDevices().getDevicesForTargetTrack (*track);
        if (ins.isEmpty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Input monitoring",
                track->getName() + " has no input yet. Choose one in its header in the Edit window (the input menu), then click I.");
            return;
        }
        auto& dev = ins.getFirst()->getInputDevice();
        using MM = te::InputDevice::MonitorMode;
        const auto m = dev.getMonitorMode();
        dev.setMonitorMode (m == MM::automatic ? MM::on : (m == MM::on ? MM::off : MM::automatic));
        updateDesk();
    }

    /** The main output's device, for its routing well. */
    juce::String mainOutputName() const
    {
        auto& dm = vs.edit.engine.getDeviceManager();
        if (auto* d = dm.getDefaultWaveOutDevice()) return d->getName();
        return "No output";
    }

    void updateDesk()
    {
        if (gone()) return;
        const auto kind = deskKind();
        model.name = track ? track->getName() : juce::String ("Main");
        if (kind == desk::StripKind::track) model.colour = scribbleColour();
        else model.colour = desk::hue (kind == desk::StripKind::bus ? desk::Role::busBand : desk::Role::outputBand, desk::current());    // a bus or output band's hue
        model.route = track ? tonkori::routing::currentDestination (*track) : mainOutputName();
        model.routeIsSource = false;
        model.inserts.clear();
        for (auto* p : currentPlugins()) model.inserts.push_back ({ slotName (*p), ! tonkori::bypass::isBypassed (*p) });
        if (auto* vp = volumePlugin())
        {
            if (! fader.isMouseButtonDown()) model.faderDb = vp->getVolumeDb();
            if (! pan.isMouseButtonDown()) model.pan = vp->getPan();
        }
        model.levelText = desk::formatDb (model.faderDb);
        model.selected = track && vs.selection.isSelected (track);
        model.frozen = track && tonkori::power::isFrozen (*track);
        model.mute = mute.getToggleState();
        model.solo = solo.getToggleState();
        model.rec = arm.getToggleState();
        model.recordable = spec.recordable;
        model.monitor = false;
        if (track && kind == desk::StripKind::track)
        {
            auto ins = vs.edit.getEditInputDevices().getDevicesForTargetTrack (*track);
            if (! ins.isEmpty())
            {
                using MM = te::InputDevice::MonitorMode;
                const auto m = ins.getFirst()->getInputDevice().getMonitorMode();
                model.monitor = m != MM::off;
                monitorBtn.setButtonText (m == MM::automatic ? "A" : "I");
            }
        }
        model.channels = meterView.channels;
        model.grDb = meterView.grDb;
        juce::String sig;
        sig << model.name << "|" << model.route << "|" << model.colour.toString() << "|" << (int) model.selected << (int) model.mute << (int) model.solo << (int) model.rec
            << (int) model.monitor << (int) model.frozen << "|" << juce::String (model.faderDb, 3) << "|" << juce::String (model.pan, 3) << "|" << monitorBtn.getButtonText()
            << "|" << (int) model.inserts.size() << "|" << hiddenInserts;
        if (sig != modelSignature)
        {
            modelSignature = sig;
            repaint();
        }
        if (isFolded() != (spec.width == desk::StripWidth::folded) && onFoldChanged) onFoldChanged();
    }

    void resizedDesk()
    {
        geo = desk::layoutStrip (spec);
        auto at = [this] (const char* n) { return geo.part (n); };
        const bool folded = spec.width == desk::StripWidth::folded;
        const auto kind = spec.kind;

        meterView.setBounds (at ("meter").expanded (1, 1));
        foldBtn.setBounds (at ("collapse"));
        foldBtn.setVisible (! at ("collapse").isEmpty());
        name.setBounds (at ("nameTile"));
        name.setVisible (track != nullptr && ! folded);

        const bool open = ! folded;
        output.setVisible (open && track != nullptr);
        pan.setVisible (open && kind != desk::StripKind::output);
        mute.setVisible (open && kind != desk::StripKind::output);
        solo.setVisible (open && kind != desk::StripKind::output);
        arm.setVisible (open && kind == desk::StripKind::track);
        monitorBtn.setVisible (open && kind == desk::StripKind::track);
        fader.setVisible (open);
        db.setVisible (open);
        for (auto* sl : inserts) sl->setVisible (false);
        for (auto* sl : sendSliders) sl->setVisible (false);
        addInsert.setVisible (false);
        if (folded) return;

        output.setBounds (at ("routing"));
        // inserts: four slots; a fifth or more and the last slot says how many more; folded, one line for all
        if (spec.insertsFolded)
        {
            hiddenInserts = inserts.size();
            addInsert.setBounds (at ("insert0"));
            addInsert.setVisible (true);
        }
        else
        {
            // four or more: three show and the fourth slot holds the rest and Add, so Add is always in reach
            const int slots = desk::sizes::insertSlots;
            const int shown = inserts.size() >= slots ? slots - 1 : inserts.size();
            hiddenInserts = inserts.size() - shown;
            for (int i = 0; i < shown; ++i)
            {
                inserts[i]->setBounds (at (("insert" + juce::String (i)).toRawUTF8()));
                inserts[i]->setVisible (true);
            }
            if (shown < slots)
            {
                addInsert.setBounds (at (("insert" + juce::String (shown)).toRawUTF8()));
                addInsert.setVisible (true);
            }
        }
        addInsert.setTooltip (hiddenInserts > 0 ? "The inserts on this strip, and Add" : "Add an insert");
        for (int i = 0; i < sendSliders.size(); ++i)
        {
            const auto r = at (("send" + juce::String (i)).toRawUTF8());
            sendSliders[i]->setVisible (! r.isEmpty());
            if (! r.isEmpty()) sendSliders[i]->setBounds (r);
        }
        pan.setBounds (at ("pan"));
        const auto ms = at ("muteSolo");
        mute.setBounds (ms.withWidth (ms.getWidth() / 2));
        solo.setBounds (ms.withTrimmedLeft (ms.getWidth() / 2));
        const auto rm = at ("recMonitor");
        arm.setBounds (rm.withWidth (rm.getWidth() / 2));
        monitorBtn.setBounds (rm.withTrimmedLeft (rm.getWidth() / 2));
        fader.setBounds (at ("faderTravel").expanded (0, desk::sizes::capHeight / 2));
        const auto ro = at ("readouts");
        db.setBounds (ro.withWidth (ro.getWidth() / 2 + 4));
    }

    void paintDesk (juce::Graphics& g)
    {
        const auto& p = desk::current();
        auto part = [this] (const char* n) { return geo.part (n).toFloat(); };
        const bool folded = spec.width == desk::StripWidth::folded;
        const desk::Pixels px (g);
        if (model.selected) px.fill (g, getLocalBounds().toFloat(), desk::stripGround (p, true));
        desk::paintNameTile (g, part ("nameTile"), model, p, folded);
        if (folded)
        {
            if (! part ("collapse").isEmpty()) desk::paintCollapse (g, part ("collapse"), true, p);
            desk::paintStripEdge (g, getLocalBounds().toFloat(), spec.kind, p);
            return;
        }
        desk::paintRouting (g, part ("routing"), model, p);
        // the insert wells no slot stands in: empty ones, and the add slot (a plus, or how many more)
        for (int i = 0; i < desk::sizes::insertSlots; ++i)
        {
            const auto r = geo.part ("insert" + juce::String (i));
            if (r.isEmpty()) break;
            bool covered = false;
            for (auto* sl : inserts) covered = covered || (sl->isVisible() && sl->getBounds() == r);
            if (covered) continue;
            if (addInsert.isVisible() && addInsert.getBounds() == r)
            {
                desk::paintWell (g, r.toFloat(), p);
                juce::String label;
                if (spec.insertsFolded)
                {
                    for (auto& in : model.inserts) label << (label.isEmpty() ? "" : ", ") << in.name;
                    if (label.isEmpty()) label = "+";
                }
                else label = hiddenInserts > 0 ? juce::String (hiddenInserts) + " more" + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")) : juce::String ("+");
                desk::drawText (g, label, r.toFloat().reduced (4.0f, 0.0f), desk::labelFont (desk::sizes::wellPoints), label == "+" ? desk::wellDimInk (p) : desk::wellInk (p));
            }
            else desk::paintInsert (g, r.toFloat(), {}, true, true, p);
        }
        if (! part ("pan").isEmpty()) desk::paintPan (g, part ("pan"), model.pan, p);
        if (! part ("muteSolo").isEmpty())
            desk::paintPill (g, part ("muteSolo"), "M", model.mute, desk::Role::mute, "S", model.solo, desk::Role::monitor, p);            // mute | solo (monitor)
        if (! part ("recMonitor").isEmpty())
            desk::paintPill (g, part ("recMonitor"), "R", model.rec, desk::Role::record, monitorBtn.getButtonText().toRawUTF8(), model.monitor, desk::Role::monitor, p);   // record arm | input monitor
        const auto travel = part ("faderTravel");
        desk::paintScale (g, part ("scale"), travel, p);
        desk::paintWell (g, part ("faderSlot"), p, 2.0f);
        const float capY = travel.getBottom() - (float) faderlaw::toPosition (model.faderDb) * travel.getHeight();
        desk::paintCap (g, { travel.getX(), capY - desk::sizes::capHeight * 0.5f, (float) desk::sizes::capWidth, (float) desk::sizes::capHeight }, spec.kind, p);
        model.meter.peakText = meterView.display.peakText;
        if (! db.isBeingEdited()) desk::paintReadouts (g, part ("readouts"), model, p);
        desk::paintCollapse (g, part ("collapse"), false, p);
        desk::paintStripEdge (g, getLocalBounds().toFloat(), spec.kind, p);
    }

private:
    juce::Label name, db;
    tonkori::ui::FineSlider fader, pan;
    tonkori::paramundo::Gesture faderGesture, panGesture;         // a drag in progress, recorded as one undo step when it ends

    // the values VolumeAndPanPlugin's setVolumeDb and setPan would set
    static float levelPosition (float db) { return juce::jlimit (0.0f, 1.0f, te::decibelsToVolumeFaderPosition (db)); }
    static float panPosition (float p)    { return (p >= -0.005f && p <= 0.005f) ? 0.0f : juce::jlimit (-1.0f, 1.0f, p); }
    juce::TextButton mute { "M" }, solo { "S" }, arm { "R" }, addInsert, addSend, output;
    juce::OwnedArray<InsertSlot> inserts;
    juce::OwnedArray<SendRow> sendSliders;
    juce::String shownSignature, shownSends;
    std::unique_ptr<LoudnessMeter> loudness;
    BarMeter meter;

    juce::String pluginSignature() const
    {
        juce::String sig;
        for (auto* p : currentPlugins()) sig << p->itemID.toString() << ";";
        return sig;
    }

    juce::String sendSignature() const
    {
        juce::String sig;
        if (track) for (auto& sd : tonkori::routing::sendsOf (*track)) sig << sd.plugin->itemID.toString() << sd.plugin->busNumber.get() << (sd.preFader ? "p" : "") << ";";
        return sig;
    }

    te::AuxSendPlugin* sendPlugin (int i) const
    {
        if (! track) return nullptr;
        auto all = tonkori::routing::sendsOf (*track);
        return i >= 0 && i < (int) all.size() ? all[(size_t) i].plugin : nullptr;
    }

    void rebuildSends()
    {
        sendSliders.clear();
        shownSends = sendSignature();
        if (! track) return;
        auto all = tonkori::routing::sendsOf (*track);
        for (int i = 0; i < (int) all.size() && i < 4; ++i)
        {
            auto* sp = all[(size_t) i].plugin;
            auto* sl = sendSliders.add (new SendRow (*sp, all[(size_t) i].preFader, vs.edit.getUndoManager()));
            if (deskMode) sl->getProperties().set ("deskLook", true);
            sl->onRightClick = [this, i] (const juce::MouseEvent&) { showSendMenu (i); };
            addAndMakeVisible (sl);
        }
        resized();
    }

void showSendMenu (int i)
    {
        auto* sp = sendPlugin (i);
        if (sp == nullptr || ! track || ! juce::isPositiveAndBelow (i, sendSliders.size())) return;
        const bool pre = tonkori::routing::sendsOf (*track)[(size_t) i].preFader;
        juce::PopupMenu m;
        m.addItem (1, "Pre-fader", true, pre);
        m.addItem (2, "Mute send", true, sp->isMute());
        m.addSeparator();
        m.addItem (3, "Remove send");
        te::Plugin::Ptr keep (sp);
        tonkori::ui::showMenu ("mixer.send", m, juce::PopupMenu::Options().withTargetComponent (sendSliders[i]), [safe = Safe (this), keep, pre] (int r)
        {
            auto* s2 = dynamic_cast<te::AuxSendPlugin*> (keep.get());
            if (r == 0 || s2 == nullptr || safe == nullptr || safe->track == nullptr) return;
            safe->vs.edit.getUndoManager().beginNewTransaction ("Send");
            if (r == 1) tonkori::routing::setPreFader (*safe->track, *s2, ! pre);
            if (r == 2) s2->setMute (! s2->isMute());
            if (r == 3) { s2->deleteFromParent(); tonkori::routing::tidy (safe->vs.edit); }
            if (safe != nullptr) safe->rebuildSends();
        });
    }

    void showAddSendMenu()
    {
        if (! track) return;
        juce::PopupMenu m;
        auto buses = tonkori::routing::buses (vs.edit);
        const auto loops = tonkori::routing::Graph (vs.edit).reaching (*track);
        int id = 1;
        for (auto* b : buses)
            if (b != track)
            {
                // greyed when the bus's sound already reaches this track (it records the bus, say): a send would be a loop
                const bool loop = loops.count (b) > 0;
                m.addItem (id + tonkori::routing::busNumberOf (*b), b->getName() + (loop ? " (it already reaches " + track->getName() + ")" : juce::String()),
                           ! loop && tonkori::routing::findSend (*track, tonkori::routing::busNumberOf (*b)) == nullptr);
            }
        if (! buses.isEmpty()) m.addSeparator();
        m.addItem (1000, "New bus + post-fader send");
        m.addItem (1001, "New bus + pre-fader send");
        // any other track takes sends too, beside what is on it
        juce::PopupMenu others;
        std::vector<te::EditItemID> tracks;
        for (auto* t : te::getAudioTracks (vs.edit))
            if (t != track && ! tonkori::routing::isBus (*t) && tonkori::routing::canTakeOutputs (*t))
            {
                const bool loop = loops.count (t) > 0;
                tracks.push_back (t->itemID);
                others.addItem (2000 + (int) tracks.size(), t->getName() + (loop ? " (it already reaches " + track->getName() + ")" : juce::String()),
                                ! loop && (! tonkori::routing::receives (*t) || tonkori::routing::findSend (*track, tonkori::routing::busNumberOf (*t)) == nullptr));
            }
        if (! tracks.empty()) { m.addSeparator(); m.addSubMenu ("Another track", others); }
        tonkori::ui::showMenu ("mixer.addSend", m, juce::PopupMenu::Options().withTargetComponent (&addSend), [safe = Safe (this), tracks] (int r)
        {
            if (r == 0 || safe == nullptr || safe->track == nullptr) return;
            const te::Selectable::WeakRef weakTrack (safe->track.get());
            auto& edit = safe->vs.edit;
            edit.getUndoManager().beginNewTransaction ("Add send");
            auto* t = dynamic_cast<te::AudioTrack*> (weakTrack.get());
            if (t != nullptr && ! t->pluginList.canInsertPlugin() && (r >= 1000 || tonkori::routing::findSend (*t, r - 1) == nullptr))
            {
                // a full chain takes no send (and gets no new bus for one)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Send",
                    "No room for a send on " + t->getName() + ": it already holds as many plug-ins as a track can. Take one off first.");
                return;
            }
            if (r > 2000)
            {
                if (auto* to = r - 2001 < (int) tracks.size() ? te::findAudioTrackForID (edit, tracks[(size_t) (r - 2001)]) : nullptr; t != nullptr && to != nullptr)
                    tonkori::routing::sendTo (*t, *to);
            }
            else if (r >= 1000)
            {
                // creating the bus adds a track: the mixer may replace this strip
                if (auto* b = tonkori::routing::createBus (edit))
                    if (auto* tt = dynamic_cast<te::AudioTrack*> (weakTrack.get()))
                        tonkori::routing::addSend (*tt, tonkori::routing::busNumberOf (*b), r == 1001);
            }
            else if (t != nullptr) tonkori::routing::addSend (*t, r - 1, false);
            if (safe != nullptr) safe->rebuildSends();
        });
    }

    void showOutputMenu()
    {
        if (! track) return;
        auto dests = tonkori::routing::destinationsFor (*track);
        const auto current = tonkori::routing::currentDestination (*track);
        juce::PopupMenu m, hw, others;
        bool amongOthers = false;
        for (int i = 0; i < (int) dests.size(); ++i)
        {
            auto& d = dests[(size_t) i];
            if (d.track != nullptr && ! tonkori::routing::isBus (*d.track))
            {
                const bool here = track->getOutput().getDestinationTrack() == d.track;
                amongOthers = amongOthers || here;
                others.addItem (i + 1, d.label, true, here);
            }
            else if (d.device.isNotEmpty()) hw.addItem (i + 1, d.label.fromFirstOccurrenceOf ("Out: ", false, false), true, current == d.label);
            else m.addItem (i + 1, d.label, true, current == d.label);
        }
        if (others.getNumItems() > 0) m.addSubMenu ("Another track", others, true, nullptr, amongOthers);
        if (hw.getNumItems() > 0) m.addSubMenu ("Hardware outputs", hw);
        tonkori::ui::showMenu ("mixer.output", m, juce::PopupMenu::Options().withTargetComponent (&output), [safe = Safe (this), dests] (int r)
        {
            if (r <= 0 || r > (int) dests.size() || safe == nullptr || safe->track == nullptr) return;
            safe->vs.edit.getUndoManager().beginNewTransaction ("Track output");
            tonkori::routing::setDestination (*safe->track, dests[(size_t) (r - 1)]);
        });
    }

    tonkori::ui::motion::Spring faderMotion;
    std::unique_ptr<juce::VBlankAttachment> faderFrame;
    double lastFaderFrame = 0.0;
    bool faderMotionStarted = false;

    void stepFader (double now)
    {
        const double dt = lastFaderFrame > 0.0 ? juce::jlimit (0.0, 0.1, now - lastFaderFrame) : 1.0 / 60.0;
        lastFaderFrame = now;
        auto* vp = volumePlugin();
        if (vp == nullptr) return;
        const double target = vp->getVolumeDb();
        if (fader.isMouseButtonDown() || ! faderMotionStarted)
        {
            faderMotion.snap (target);
            faderMotionStarted = true;
        }
        else
        {
            faderMotion.target = target;
            faderMotion.omega = 97.0;      // 98 % in about 60 ms
            faderMotion.zeta = 1.0;
            faderMotion.step (dt);
        }
        if (! fader.isMouseButtonDown() && std::abs (fader.getValue() - faderMotion.value) > 0.001)
            fader.setValue (faderMotion.value, juce::dontSendNotification);
    }

    /** A move made with the session stopped that the track's lane will take back on playback: the status bar says
        so, and how to keep a fixed level (the owner, 14 Dec: "fader settings don't save"). */
    void noteLane (te::AutomatableParameter* p)
    {
        if (p == nullptr || track == nullptr || gone() || ! vs.say || vs.edit.getTransport().isPlaying()) return;
        if (const auto m = tonkori::automodes::followsLane (*track, *p); m.isNotEmpty()) vs.say (m);
    }

    te::VolumeAndPanPlugin* volumePlugin() const
    {
        if (gone()) return nullptr;
        return track ? track->getVolumePlugin() : vs.edit.getMasterVolumePlugin().get();
    }

    juce::Array<te::Plugin*> currentPlugins() const
    {
        if (gone()) return {};
        if (track)
        {
            auto list = userPlugins (*track);
            if (console)                               // a long strip shows its modules in their own sections, not again as inserts
                list.removeIf ([] (te::Plugin* p) { return p->state.hasProperty (console::slotProp); });
            return list;
        }
        juce::Array<te::Plugin*> r;
        for (auto* p : vs.edit.getMasterPluginList()) r.add (p);
        return r;
    }

    void rebuildInserts()
    {
        inserts.clear();
        shownSignature = pluginSignature();
        for (auto* p : currentPlugins())
        {
            auto* b = inserts.add (new InsertSlot (*p));
            if (deskMode) b->getProperties().set ("deskLook", true);
            b->onRightClick = [safe = Safe (this)] (InsertSlot& slot)
            {
                if (safe == nullptr || safe->gone()) return;
                if (auto* pl = slot.getPlugin()) showPluginSlotMenu (*pl, &slot, safe->rebuildLater());
            };
            addAndMakeVisible (b);
            if (inserts.size() >= 6) break;
        }
        resized();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (reorder.active) { finishReorder(); return; }
        if (! e.mods.isPopupMenu()) return;
        if (e.eventComponent == this || e.eventComponent == &name || e.eventComponent == &meter || e.eventComponent == &db || e.eventComponent == &meterView)
            showStripMenu();
    }

    /** Right-click on a strip: everything about this channel. Items run after the menu closes,
        when the mixer may have replaced this strip: each goes through a safe pointer. */
    void showStripMenu()
    {
        if (gone()) return;
        const Safe safe (this);
        auto with = [safe] (std::function<void (ChannelStrip&)> f) { return [safe, f] { if (safe != nullptr && ! safe->gone()) f (*safe); }; };
        juce::PopupMenu m;
        m.addSectionHeader (track ? track->getName() : juce::String ("Master"));
        if (track)
        {
            m.addItem ("Rename...", with ([] (ChannelStrip& s) { s.name.showEditor(); }));
            juce::PopupMenu colourMenu;
            for (int i = 0; i < 10; ++i)
                colourMenu.addColouredItem (100 + i, "Colour " + juce::String (i + 1), colours::trackColour (i), true, false, nullptr);
            m.addSubMenu ("Colour", colourMenu);
            m.addSeparator();
            m.addItem ("Mute", true, track->isMuted (false), with ([] (ChannelStrip& s) { s.mute.triggerClick(); }));
            m.addItem ("Solo", true, track->isSolo (false), with ([] (ChannelStrip& s) { s.solo.triggerClick(); }));
            if (arm.isVisible()) m.addItem ("Record arm", with ([] (ChannelStrip& s) { s.arm.triggerClick(); }));
            m.addSeparator();
            m.addItem ("Insert plug-in...", with ([] (ChannelStrip& s) { if (s.vs.insertPluginOn && s.track) s.vs.insertPluginOn (*s.track); }));
            m.addItem ("Add send...", with ([] (ChannelStrip& s) { s.showAddSendMenu(); }));
            m.addItem ("Output...", with ([] (ChannelStrip& s) { s.showOutputMenu(); }));
            if (tonkori::routing::canTakeOutputs (*track))
            {
                const bool bus = tonkori::routing::isBus (*track);
                m.addItem (bus ? "Show as a Track" : "Show as a Bus", with ([bus] (ChannelStrip& s) { showAs (s.vs, *s.track, ! bus); }));
            }
            m.addSeparator();
            addAutomationMenu (m, vs, *track);
            m.addSeparator();
            m.addItem ("Freeze (render its plug-ins once, switch them off)", true, tonkori::power::isFrozen (*track), with ([] (ChannelStrip& s)
            {
                if (! s.track || ! s.vs.runCommand) return;
                s.vs.selection.selectOnly (s.track.get());
                s.vs.runCommand ("Freeze Selected Tracks");
            }));
        }
        else
        {
            m.addItem ("Insert plug-in on the master...", with ([] (ChannelStrip& s) { s.addInsert.triggerClick(); }));
            vs.addCommands (m, { "Loudness Meter", "Meter Bridge" });
        }
        m.addSeparator();
        m.addItem ("Fader to 0 dB", with ([] (ChannelStrip& s) { s.vs.edit.getUndoManager().beginNewTransaction ("Fader"); s.fader.setValue (0.0); }));
        m.addItem ("Pan to centre", with ([] (ChannelStrip& s) { s.vs.edit.getUndoManager().beginNewTransaction ("Pan"); s.pan.setValue (0.0); }));
        if (track)
        {
            m.addSeparator();
            m.addItem ("Delete track", with ([] (ChannelStrip& s)
            {
                if (! s.track) return;
                s.vs.edit.getUndoManager().beginNewTransaction ("Delete track");
                te::Selectable::WeakRef ref (s.track.get());
                juce::MessageManager::callAsync ([ref]
                {
                    if (auto* t = dynamic_cast<te::Track*> (ref.get()))     // gone if the session closed meanwhile
                        t->edit.deleteTrack (t);
                });
            }));
        }
        tonkori::ui::showMenu ("mixer.strip", m, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe] (int r)
        {
            if (safe != nullptr && ! safe->gone() && safe->track != nullptr && r >= 100 && r < 110)
            {
                safe->track->setColour (colours::trackColour (r - 100));
                safe->track->state.setProperty ("tkColourSlot", r - 100, nullptr);
                safe->vs.changed();
            }
        });
    }
};

//==============================================================================
/** A band of the desk (Build 67): its name, how many strips, where their meters listen, its fold; and its strips in
    a row that scrolls sideways. Tracks and inputs on top, buses and returns in the middle, the outputs at the bottom:
    what a strip is follows from where it sits. */
class DeskBand : public juce::Component
{
public:
    enum class Kind { tracks, buses, outputs };

    explicit DeskBand (Kind k) : kind (k)
    {
        const char* ids[] { "mixer.band.tracks", "mixer.band.buses", "mixer.band.outputs" };
        foldBtn.setComponentID (ids[(int) k]);
        foldBtn.setTooltip ("Fold the band to a row of meters, or open it again");
        addAndMakeVisible (foldBtn);
        view.setViewedComponent (&row, false);
        view.setScrollBarsShown (false, true);
        view.setScrollBarThickness (8);
        addAndMakeVisible (view);
    }

    const Kind kind;
    desk::DeskButton foldBtn { "Fold" };
    juce::Viewport view;
    juce::Component row;
    juce::Array<ChannelStrip*> strips;                   // owned by the layout
    bool folded = false;                                 // folded by hand (kept in the settings)
    bool autoFolded = false;                             // folded because the window is short
    bool forceOpen = false;                              // opened by hand while the window is short: it scrolls instead
    bool showFolded = false;                             // as it stands on screen

    static constexpr int pad = 10, gap = 4;

    juce::String title() const   { return kind == Kind::tracks ? "Tracks and inputs" : kind == Kind::buses ? "Buses and returns" : "Outputs"; }
    juce::String note() const    { return kind == Kind::tracks ? "metered before the fader" : "metered after the fader"; }

    /** The height for strips of this spec (a folded band: its row of meters). */
    int heightFor (const desk::StripSpec& s) const
    {
        const int rowH = folded ? desk::sizes::foldedBandHeight : desk::layoutStrip (s).height;
        return desk::sizes::bandHeader + rowH + pad + 8;
    }

    void place (const desk::StripSpec& templ)
    {
        showFolded = folded;
        foldBtn.setButtonText (folded ? "Open" : "Fold");
        int x = 0;
        for (auto* st : strips)
        {
            auto s = templ;
            s.kind = st->deskKind();
            s.recordable = s.kind == desk::StripKind::track;
            s.pan = s.pills = s.kind != desk::StripKind::output;
            if (folded) { s.width = desk::StripWidth::folded; s.compact = true; }
            else if (st->isFolded()) s.width = desk::StripWidth::folded;
            st->setDeskSpec (s);
            const auto geo = desk::layoutStrip (s);
            st->setBounds (x, 0, geo.width, geo.height);
            x += geo.width + gap;
        }
        const int h = strips.isEmpty() ? 0 : strips.getFirst()->getHeight();
        row.setSize (std::max (x - gap, view.getWidth()), h);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (pad, 0).withTrimmedBottom (pad);
        auto header = r.removeFromTop (desk::sizes::bandHeader);
        foldBtn.setButtonText (showFolded ? "Open" : "Fold");
        foldBtn.setBounds (header.removeFromRight (48).withSizeKeepingCentre (48, 18));
        view.setBounds (r);
        row.setSize (std::max (row.getWidth(), r.getWidth()), row.getHeight());
    }

    void paint (juce::Graphics& g) override
    {
        const auto& p = desk::current();
        const desk::Pixels px (g);
        auto panel = getLocalBounds().toFloat();
        px.fillRounded (g, panel, 8.0f, desk::band (p));
        px.hline (g, panel.getX() + 8.0f, panel.getRight() - 8.0f, panel.getY(), desk::tileLight (p, false));
        if (kind != Kind::tracks)
        {
            // a bus or output band's own hue along its left edge
            const auto edge = kind == Kind::buses ? desk::bandInk (desk::Role::busBand, p) : desk::bandInk (desk::Role::outputBand, p);        // bus or output edge
            px.fill (g, { panel.getX(), panel.getY() + 8.0f, 3.0f, panel.getHeight() - 16.0f }, edge);
        }
        auto header = getLocalBounds().reduced (pad, 0).removeFromTop (desk::sizes::bandHeader).toFloat();
        const auto titleInk = kind == Kind::tracks ? desk::figureInk (p)
                                                   : (kind == Kind::buses ? desk::bandInk (desk::Role::busBand, p) : desk::bandInk (desk::Role::outputBand, p));   // bus or output label
        const auto titleFont = desk::labelFont (11.0f).withExtraKerningFactor (0.02f);
        const auto t = title().toUpperCase();
        desk::drawText (g, t, header, titleFont, titleInk);
        float x = header.getX() + juce::GlyphArrangement::getStringWidth (titleFont, t) + 10.0f;
        const auto count = juce::String (strips.size());
        desk::drawText (g, count, header.withX (x), desk::numberFont (10.5f), desk::scaleInk (p));
        x += juce::GlyphArrangement::getStringWidth (desk::numberFont (10.5f), count) + 10.0f;
        desk::drawText (g, note().toUpperCase(), header.withX (x).withRight (header.getRight() - 56.0f), desk::labelFont (10.0f), desk::scaleInk (p));
    }
};

//==============================================================================
/** The desk (Build 67): the top bar with its display, the three bands as rows, and the Control Room and the sidebar
    fixed at the right. Meters run once a display frame; figures twice a second. */
class DeskLayout : public juce::Component
{
public:
    explicit DeskLayout (ViewState& v) : vs (v), hub (v.edit.engine)
    {
        desk::markRegion (topBar, "top bar");
        desk::markRegion (controlRoom, "control room");
        desk::markRegion (sidebar, "sidebar");
        for (auto* c : { &topBar, &controlRoom, &sidebar }) addAndMakeVisible (*c);
        topBar.addAndMakeVisible (topDisplay);
        controlRoom.addAndMakeVisible (roomDisplay);
        sidebar.addAndMakeVisible (sideDisplay);
        if (vs.loudness != nullptr)
        {
            loudness = std::make_unique<LoudnessMeter> (*vs.loudness, true);
            controlRoom.addAndMakeVisible (*loudness);
        }

        bandsView.setViewedComponent (&bandsColumn, false);
        bandsView.setScrollBarsShown (true, false);
        bandsView.setScrollBarThickness (8);
        addAndMakeVisible (bandsView);
        for (auto* b : { &tracksBand, &busesBand, &outputsBand })
        {
            bandsColumn.addAndMakeVisible (*b);
            b->foldBtn.onClick = [this, b] { toggleBandFold (*b); };
        }

        auto& p = props();
        tracksBand.folded = p.getBoolValue ("tkDeskFoldTracks", false);
        busesBand.folded = p.getBoolValue ("tkDeskFoldBuses", false);
        outputsBand.folded = p.getBoolValue ("tkDeskFoldOutputs", false);

        panLawBtn.setTooltip ("The session's pan law: linear (centre at 0 dB, bit-exact), or a centre of -3, -4.5 or -6 dB");
        panLawBtn.onClick = [this] { showPanLawMenu(); };
        rmsBtn.setTooltip ("Read RMS with the +3 dB alignment: a sine reads its peak level");
        rmsBtn.setClickingTogglesState (false);
        rmsBtn.onClick = [this] { setOption (Option::rmsPlus3, ! option (Option::rmsPlus3)); };
        oversBtn.setTooltip ("How many full-scale samples in a row light an over");
        oversBtn.onClick = [this] { showOversMenu(); };
        wideBtn.setTooltip ("Wide strips: room for longer plug-in names");
        wideBtn.onClick = [this] { setOption (Option::wideStrips, ! option (Option::wideStrips)); };
        insertsBtn.setTooltip ("Fold every strip's inserts to one line");
        insertsBtn.onClick = [this] { setOption (Option::foldInserts, ! option (Option::foldInserts)); };
        sendsBtn.setTooltip ("Fold every strip's sends away");
        sendsBtn.onClick = [this] { setOption (Option::foldSends, ! option (Option::foldSends)); };
        for (auto* b : { &panLawBtn, &rmsBtn, &oversBtn, &wideBtn, &insertsBtn, &sendsBtn }) sidebar.addAndMakeVisible (*b);

        rebuild();
    }

    ~DeskLayout() override
    {
        strips.clear();
        master = nullptr;
    }

    enum class Option { foldTracks, foldBuses, foldOutputs, wideStrips, foldInserts, foldSends, rmsPlus3 };

    bool option (Option o) const
    {
        switch (o)
        {
            // a band as it stands on screen: folded by hand, or for room where the window is short (Build 70: the menu
            // showed a band folded for room as open, and choosing it folded it by hand, with nothing to see)
            case Option::foldTracks:  return tracksBand.folded;
            case Option::foldBuses:   return busesBand.folded || busesBand.autoFolded;
            case Option::foldOutputs: return outputsBand.folded || outputsBand.autoFolded;
            case Option::wideStrips:  return props().getBoolValue ("tkDeskWide", false);
            case Option::foldInserts: return props().getBoolValue ("tkDeskFoldInserts", false);
            case Option::foldSends:   return props().getBoolValue ("tkDeskFoldSends", false);
            case Option::rmsPlus3:    return hub.rmsPlus3;
        }
        return false;
    }

    void setOption (Option o, bool on)
    {
        switch (o)
        {
            case Option::foldTracks:  tracksBand.folded = on; props().setValue ("tkDeskFoldTracks", on); break;
            case Option::foldBuses:   busesBand.folded = on; busesBand.forceOpen = false; props().setValue ("tkDeskFoldBuses", on); break;
            case Option::foldOutputs: outputsBand.folded = on; outputsBand.forceOpen = false; props().setValue ("tkDeskFoldOutputs", on); break;
            case Option::wideStrips:  props().setValue ("tkDeskWide", on); break;
            case Option::foldInserts: props().setValue ("tkDeskFoldInserts", on); break;
            case Option::foldSends:   props().setValue ("tkDeskFoldSends", on); break;
            case Option::rmsPlus3:    hub.setRmsPlus3 (on); break;
        }
        refreshSidebar();
        resized();
        // a band opened by hand where the window is short opens, the column scrolling, as a band folded for room opens
        // with its Fold button (Build 70: it folded for room again at once, so one click on Fold showed nothing and the
        // menu could not open it at all)
        if (! on && (o == Option::foldBuses || o == Option::foldOutputs))
            if (auto& b = o == Option::foldBuses ? busesBand : outputsBand; b.autoFolded)
            {
                b.forceOpen = true;
                resized();
            }
    }

    int overSamples() const { return hub.overSamples; }
    void setOverSamples (int n) { hub.setOverSamples (n); refreshSidebar(); }

    /** The tracks on the desk changed: strips made anew. */
    void rebuild()
    {
        strips.clear();
        tracksBand.strips.clear();
        busesBand.strips.clear();
        outputsBand.strips.clear();
        shown = tonkori::groups::mixerTracks (vs.edit);
        int i = 0;
        for (auto* t : shown)
        {
            auto* st = strips.add (new ChannelStrip (vs, t, i++, true));
            st->tagForRobot();
            st->onFoldChanged = [this] { resized(); };
            auto& band = tonkori::routing::isBus (*t) ? busesBand : tracksBand;
            band.strips.add (st);
            band.row.addAndMakeVisible (st);
        }
        if (master == nullptr)
        {
            master = std::make_unique<ChannelStrip> (vs, nullptr, 0, true);
            master->onFoldChanged = [this] { resized(); };
            master->getProperties().set ("mainOutput", true);
        }
        outputsBand.strips.add (master.get());
        outputsBand.row.addAndMakeVisible (*master);
        attachMeters();
        refreshSidebar();
        resized();
        repaint();
    }

    bool needsRebuild() const { return tonkori::groups::mixerTracks (vs.edit) != shown; }

    /** The mixer's timer (30 a second): the strips follow the session. */
    void tick()
    {
        for (auto* s : strips) s->update();
        if (master) master->update();
        int trackSends = 0, busSends = 0;
        for (auto* st : tracksBand.strips) trackSends = std::max (trackSends, st->numSends());
        for (auto* st : busesBand.strips) busSends = std::max (busSends, st->numSends());
        if (trackSends != tracksBandSends || busSends != busesBandSends) { tracksBandSends = trackSends; busesBandSends = busSends; resized(); }
        if (++ticks % 15 == 0) attachMeters();        // twice a second: a track whose fader came back gets its meter again
        refreshDisplays();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 0).withTrimmedBottom (12);
        topBar.setBounds (r.removeFromTop (44));
        auto bar = topBar.getLocalBounds();
        topDisplay.setBounds (bar.removeFromRight (200).withSizeKeepingCentre (200, 28));
        r.removeFromTop (4);
        const bool roomy = r.getWidth() >= 640;
        controlRoom.setVisible (roomy);
        sidebar.setVisible (roomy);
        if (roomy)
        {
            auto column = r.removeFromRight (288);
            r.removeFromRight (12);
            const int crH = 14 + 22 + 100 + (loudness != nullptr ? 62 : 0) + 14;
            controlRoom.setBounds (column.removeFromTop (crH));
            column.removeFromTop (12);
            sidebar.setBounds (column.removeFromTop (std::min (column.getHeight(), 330)));
            layoutControlRoom();
            layoutSidebar();
        }
        bandsView.setBounds (r);
        // the robot's room: the bands planned for a desk of that height, whatever the window gives (the column scrolls)
        const int planHeight = robotRoom > 0 ? juce::jmax (1, robotRoom - (getHeight() - r.getHeight())) : r.getHeight();
        layoutBands (r.getWidth() - (bandsView.isVerticalScrollBarShown() ? 8 : 0), planHeight);
    }

    void setRobotRoom (int pointsTall)
    {
        if (robotRoom == juce::jmax (0, pointsTall)) return;
        robotRoom = juce::jmax (0, pointsTall);
        if (! getLocalBounds().isEmpty()) resized();
    }

    void bandsAsTheyCome()
    {
        for (auto* b : { &tracksBand, &busesBand, &outputsBand }) b->forceOpen = false;
        resized();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& p = desk::current();
        g.fillAll (desk::ground (p));
        const desk::Pixels px (g);
        // the top bar: its name, and a rule under it
        auto bar = topBar.getBounds();
        desk::drawText (g, "MIXER", bar.toFloat().withWidth (120.0f), desk::labelFont (12.0f).withExtraKerningFactor (0.02f), desk::inkOn (juce::Colour (p.text), desk::ground (p), p));
        px.hline (g, (float) bar.getX(), (float) bar.getRight(), (float) bar.getBottom() - 1.0f, juce::Colour (p.line));
        for (auto* panel : { &controlRoom, &sidebar })
        {
            if (! panel->isVisible()) continue;
            const auto b = panel->getBounds().toFloat();
            px.fillRounded (g, b, 8.0f, desk::band (p));
            px.hline (g, b.getX() + 8.0f, b.getRight() - 8.0f, b.getY(), desk::tileLight (p, false));
        }
        if (controlRoom.isVisible())
            desk::drawText (g, "CONTROL ROOM", controlRoom.getBounds().toFloat().reduced (12.0f, 0.0f).withTrimmedTop (8.0f).withHeight (18.0f), desk::labelFont (11.0f), desk::figureInk (p));
        if (sidebar.isVisible())
            for (auto& [text, y] : sideLabels)
                desk::drawText (g, text, juce::Rectangle<float> ((float) sidebar.getX() + 12.0f, (float) (sidebar.getY() + y), 200.0f, 16.0f), desk::labelFont (10.0f), desk::scaleInk (p));
    }

    /** Hidden, the strips let go of plug-ins and sends that left their tracks (as the classic strips do). */
    void letGoOfRemoved()
    {
        for (auto* st : strips) st->letGoOfRemoved();
        if (master) master->letGoOfRemoved();
    }

    // for the robot
    juce::Component& topBarRegion() { return topBar; }
    desk::AzureDisplay& mainDisplay() { return roomDisplay; }
    DeskBand& bandFor (DeskBand::Kind k) { return k == DeskBand::Kind::tracks ? tracksBand : k == DeskBand::Kind::buses ? busesBand : outputsBand; }
    ChannelStrip* mainStrip() const { return master.get(); }
    juce::OwnedArray<ChannelStrip>& allStrips() { return strips; }

private:
    ViewState& vs;
    desk::MeterHub hub;
    juce::Component topBar, controlRoom, sidebar;
    desk::AzureDisplay topDisplay { "Faders show" }, roomDisplay { "Main" }, sideDisplay { "Mix and meters" };
    std::unique_ptr<LoudnessMeter> loudness;
    juce::Viewport bandsView;
    juce::Component bandsColumn;
    DeskBand tracksBand { DeskBand::Kind::tracks }, busesBand { DeskBand::Kind::buses }, outputsBand { DeskBand::Kind::outputs };
    juce::OwnedArray<ChannelStrip> strips;
    std::unique_ptr<ChannelStrip> master;
    juce::Array<te::AudioTrack*> shown;
    desk::DeskButton panLawBtn { "Pan law", "mixer.panLaw" }, rmsBtn { "RMS +3 dB", "mixer.rmsPlus3" }, oversBtn { "Overs 3", "mixer.overs" },
                     wideBtn { "Wide", "mixer.wide" }, insertsBtn { "Fold inserts", "mixer.foldInserts" }, sendsBtn { "Fold sends", "mixer.foldSends" };
    std::vector<std::pair<juce::String, int>> sideLabels;
    int tracksBandSends = 0, busesBandSends = 0, ticks = 0;
    int robotRoom = 0;                                   // Mixer::setDeskRoomForRobot
    juce::VBlankAttachment vblank { this, [this] { frame(); } };

    juce::PropertiesFile& props() const { return vs.edit.engine.getPropertyStorage().getPropertiesFile(); }

    /** A band's Fold button: folded (by hand or for room), it opens, the column scrolling where the window is short;
        open, it folds by hand. The menu's command does the same. */
    void toggleBandFold (DeskBand& b)
    {
        const auto o = &b == &tracksBand ? Option::foldTracks : &b == &busesBand ? Option::foldBuses : Option::foldOutputs;
        setOption (o, ! option (o));
    }

    void attachMeters()
    {
        for (auto* s : strips)
            if (auto* t = s->getTrack())
                s->getMeterView().setCore (hub.coreFor (*t));
        if (master) master->getMeterView().setCore (hub.masterCore (vs.edit));
    }

    /** Once a display frame: every meter reads its core. */
    void frame()
    {
        if (! isShowing()) return;
        const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        for (auto* s : strips) { s->getMeterView().display.rmsPlus3 = hub.rmsPlus3; s->getMeterView().frame (now); }
        if (master) { master->getMeterView().display.rmsPlus3 = hub.rmsPlus3; master->getMeterView().frame (now); }
    }

    /** The bands in the height there is. The tracks' faders come first: from the full layout (200, 120 and 120
        points of travel), the outputs shorten, then the buses, then the tracks to 136; then the outputs fold to a row
        of meters, then the buses; then the tracks shorten to 64 and their inserts and sends fold. When even that is
        too tall (a docked mixer), nothing folds for room: the strips stay whole and the column scrolls. A band folded
        by hand stays folded. */
    void layoutBands (int width, int height)
    {
        desk::StripSpec templ;
        templ.insertsFolded = props().getBoolValue ("tkDeskFoldInserts", false);
        templ.sendsFolded = props().getBoolValue ("tkDeskFoldSends", false);
        templ.width = props().getBoolValue ("tkDeskWide", false) ? desk::StripWidth::wide : desk::StripWidth::normal;
        struct Plan { int tracks, buses, outputs; bool foldOutputs, foldBuses, tight; };
        static const Plan plans[] {
            { 200, 120, 120, false, false, false }, { 200, 120, 64, false, false, false }, { 200, 88, 64, false, false, false },
            { 168, 88, 64, false, false, false }, { 136, 88, 64, false, false, false }, { 136, 88, 64, true, false, false },
            { 136, 88, 64, true, true, false }, { 112, 88, 64, true, true, false }, { 88, 88, 64, true, true, false },
            { 64, 88, 64, true, true, false }, { 64, 88, 64, true, true, true } };
        auto specFor = [&] (desk::StripKind k, int travel, bool tight)
        {
            auto s = templ;
            s.kind = k;
            s.faderTravel = travel;
            s.recordable = k == desk::StripKind::track;
            s.pan = s.pills = k != desk::StripKind::output;
            s.sends = k == desk::StripKind::track ? tracksBandSends : k == desk::StripKind::bus ? busesBandSends : 0;
            if (k != desk::StripKind::track) s.insertsFolded = true;          // a bus's and an output's inserts on one line
            if (k == desk::StripKind::output) s.sendsFolded = true;
            if (tight) { s.insertsFolded = true; s.sendsFolded = true; }
            return s;
        };
        const bool handTracks = tracksBand.folded, handBuses = busesBand.folded, handOutputs = outputsBand.folded;
        auto heightOf = [&] (const Plan& p)
        {
            busesBand.folded = handBuses || (p.foldBuses && ! busesBand.forceOpen);
            outputsBand.folded = handOutputs || (p.foldOutputs && ! outputsBand.forceOpen);
            int h = tracksBand.heightFor (specFor (desk::StripKind::track, p.tracks, p.tight)) + 12
                    + outputsBand.heightFor (specFor (desk::StripKind::output, p.outputs, p.tight));
            if (! busesBand.strips.isEmpty()) h += busesBand.heightFor (specFor (desk::StripKind::bus, p.buses, p.tight)) + 12;
            return h;
        };
        // nothing fits (a docked mixer): nothing folds for room, the strips stay whole and the column scrolls
        static const Plan scroll { 64, 64, 64, false, false, true };
        const Plan* chosen = &scroll;
        for (auto& p : plans) if (heightOf (p) <= height) { chosen = &p; break; }
        heightOf (*chosen);                                  // the folds of the plan chosen
        tracksBand.folded = handTracks;

        int y = 0;
        auto placeBand = [&] (DeskBand& b, desk::StripKind k, int travel)
        {
            const auto s = specFor (k, travel, chosen->tight);
            const int h = b.heightFor (s);
            b.setBounds (0, y, width, h);
            b.place (s);
            y += h + 12;
        };
        placeBand (tracksBand, desk::StripKind::track, chosen->tracks);
        busesBand.setVisible (! busesBand.strips.isEmpty());
        if (busesBand.isVisible()) placeBand (busesBand, desk::StripKind::bus, chosen->buses);
        placeBand (outputsBand, desk::StripKind::output, chosen->outputs);
        bandsColumn.setSize (width, y - 12);
        // the band folds the plan made are not the hand's: what is kept is only what a click on Fold set
        busesBand.autoFolded = busesBand.folded && ! handBuses;
        outputsBand.autoFolded = outputsBand.folded && ! handOutputs;
        busesBand.folded = handBuses;
        outputsBand.folded = handOutputs;
    }

    void layoutControlRoom()
    {
        auto r = controlRoom.getLocalBounds().reduced (12, 0).withTrimmedTop (30);
        roomDisplay.setBounds (r.removeFromTop (92));
        r.removeFromTop (8);
        if (loudness) loudness->setBounds (r.removeFromTop (56));
    }

    void layoutSidebar()
    {
        sideLabels.clear();
        auto r = sidebar.getLocalBounds().reduced (12, 0);
        r.removeFromTop (12);
        sideDisplay.setBounds (r.removeFromTop (std::max (70, sideDisplay.idealHeight())));
        r.removeFromTop (10);
        sideLabels.push_back ({ "PAN LAW", r.getY() });
        r.removeFromTop (18);
        panLawBtn.setBounds (r.removeFromTop (22));
        r.removeFromTop (10);
        sideLabels.push_back ({ "METERS", r.getY() });
        r.removeFromTop (18);
        auto row = r.removeFromTop (22);
        rmsBtn.setBounds (row.removeFromLeft (row.getWidth() / 2 - 3));
        row.removeFromLeft (6);
        oversBtn.setBounds (row);
        r.removeFromTop (10);
        sideLabels.push_back ({ "VIEW", r.getY() });
        r.removeFromTop (18);
        auto v = r.removeFromTop (22);
        const int w = (v.getWidth() - 12) / 3;
        wideBtn.setBounds (v.removeFromLeft (w)); v.removeFromLeft (6);
        insertsBtn.setBounds (v.removeFromLeft (w)); v.removeFromLeft (6);
        sendsBtn.setBounds (v);
    }

    void refreshSidebar()
    {
        panLawBtn.setButtonText (tonkori::panlaw::name (tonkori::panlaw::get (vs.edit)));
        rmsBtn.setToggleState (hub.rmsPlus3, juce::dontSendNotification);
        oversBtn.setButtonText ("Overs " + juce::String (hub.overSamples));
        wideBtn.setToggleState (option (Option::wideStrips), juce::dontSendNotification);
        insertsBtn.setToggleState (option (Option::foldInserts), juce::dontSendNotification);
        sendsBtn.setToggleState (option (Option::foldSends), juce::dontSendNotification);
        refreshDisplays();
        repaint();
    }

    void refreshDisplays()
    {
        using Line = desk::AzureDisplay::Line;
        const auto dot = juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "));
        topDisplay.setLines ({ Line { { { "FADERS  ", false }, { "MAIN MIX", false } }, false } });

        // the Control Room: the main output, its level, the meters' reference; an over on the main output, reversed
        juce::String level = desk::formatDb (master ? master->deskModel().faderDb : 0.0);
        const bool over = master != nullptr && (master->getMeterView().display.overLit[0] || master->getMeterView().display.overLit[1]);
        std::vector<desk::AzureDisplay::Run> first { { "MAIN" + dot + (master ? master->deskModel().route.toUpperCase().substring (0, 18) : juce::String()), false } };
        if (over) first.push_back ({ "OVER", true });
        const float ref = vs.meters != nullptr ? vs.meters->referenceDbfs : -18.0f;
        roomDisplay.setLines ({ Line { first, false },
                                Line { { { level + " dB", false } }, true },
                                Line { { { "REF " + desk::formatDb (ref, 0) + " dBFS", false } }, false } });

        const auto law = tonkori::panlaw::get (vs.edit);
        const juce::String lawText = law == tonkori::panlaw::Law::linear ? "LINEAR"
                                   : law == tonkori::panlaw::Law::minus3 ? desk::minusSign() + "3 dB" : law == tonkori::panlaw::Law::minus4point5 ? desk::minusSign() + "4.5 dB" : desk::minusSign() + "6 dB";
        sideDisplay.setLines ({ Line { { { "MIX FOR" + dot + "MAIN", false } }, false },
                                Line { { { "PAN LAW" + dot + lawText, false } }, false },
                                Line { { { "RMS" + dot + (hub.rmsPlus3 ? "+3 dB ALIGNED" : "PLAIN"), false } }, false },
                                Line { { { "OVERS" + dot + juce::String (hub.overSamples) + (hub.overSamples == 1 ? " SAMPLE" : " SAMPLES"), false } }, false } });
    }

    void showPanLawMenu()
    {
        juce::PopupMenu m;
        const auto now = tonkori::panlaw::get (vs.edit);
        for (auto l : { tonkori::panlaw::Law::linear, tonkori::panlaw::Law::minus3, tonkori::panlaw::Law::minus4point5, tonkori::panlaw::Law::minus6 })
            m.addItem (1 + (int) l, tonkori::panlaw::name (l), true, l == now);
        tonkori::ui::showMenu ("mixer.panLaw", m, juce::PopupMenu::Options().withTargetComponent (&panLawBtn), [safe = juce::Component::SafePointer<DeskLayout> (this)] (int r)
        {
            if (r <= 0 || safe == nullptr) return;
            safe->vs.edit.getUndoManager().beginNewTransaction ("Pan law");
            tonkori::panlaw::set (safe->vs.edit, (tonkori::panlaw::Law) (r - 1));
            safe->refreshSidebar();
        });
    }

    void showOversMenu()
    {
        juce::PopupMenu m;
        for (int n = 1; n <= 10; ++n) m.addItem (n, juce::String (n) + (n == 1 ? " sample" : " samples") + " in a row", true, n == hub.overSamples);
        tonkori::ui::showMenu ("mixer.overs", m, juce::PopupMenu::Options().withTargetComponent (&oversBtn), [safe = juce::Component::SafePointer<DeskLayout> (this)] (int r)
        {
            if (r > 0 && safe != nullptr) safe->setOverSamples (r);
        });
    }
};

//==============================================================================
Mixer::Mixer (ViewState& v) : vs (v), panLawKeeper (std::make_unique<tonkori::panlaw::Keeper> (v.edit))
{
    addBus.setButtonText ("+ Bus");
    addBus.setTooltip ("New bus (aux) track: an Aux Return you can send to or route tracks into");
    addBus.setWantsKeyboardFocus (false);
    addBus.onClick = [this] { vs.edit.getUndoManager().beginNewTransaction ("New bus"); tonkori::routing::createBus (vs.edit); };
    addAndMakeVisible (addBus);
    viewport.setViewedComponent (&strips, false);
    viewport.setScrollBarsShown (true, true);             // up and down too: long strips keep their full height
    viewport.setScrollBarThickness (8);
    addAndMakeVisible (viewport);
    rebuild();
    startTimerHz (30);
}

bool Mixer::deskOption (int o) const              { return deskView != nullptr && deskView->option ((DeskLayout::Option) o); }
void Mixer::setDeskOption (int o, bool on)        { if (deskView != nullptr) deskView->setOption ((DeskLayout::Option) o, on); }
int Mixer::deskOverSamples() const                { return deskView != nullptr ? deskView->overSamples() : 3; }
void Mixer::setDeskOverSamples (int n)            { if (deskView != nullptr) deskView->setOverSamples (n); }
juce::Component* Mixer::deskComponent() const     { return deskView.get(); }
void Mixer::setDeskRoomForRobot (int h)            { deskRoomForRobot = juce::jmax (0, h); if (deskView != nullptr) deskView->setRobotRoom (deskRoomForRobot); }
void Mixer::deskBandsAsTheyCome()                  { if (deskView != nullptr) deskView->bandsAsTheyCome(); }

Mixer::~Mixer() = default;

void Mixer::paint (juce::Graphics& g)
{
    if (deskView != nullptr) return;                   // the desk paints itself
    material::fill (g, *this, getLocalBounds(), colours::bg, colours::schemeName);
    if (relief::on())
    {
        // the desk's front edge catches the light; the floor between the strips and the master is sunk
        relief::cast (g, getLocalBounds().toFloat().withTrimmedTop (1.0f), relief::From::above, 7.0f, 0.8f);
        g.setColour (relief::lit (1.2f));
        g.fillRect (0.0f, 0.0f, (float) getWidth(), 1.0f);
    }
    else
    {
        g.setColour (colours::lineStrong);
        g.drawHorizontalLine (0, 0.0f, (float) getWidth());
    }
    paintBadge (g);
}

/** The console's badge, where a desk carries its maker's: a small plate by the master with the tree mark cut into
    it and the name under it. Only on the Classic Console, and only where there is room for it. */
void Mixer::paintBadge (juce::Graphics& g)
{
    if (! vs.consoleView || badge.getHeight() < 70) return;
    const auto plate = badge.toFloat();
    relief::raised (g, plate, 3.0f, colours::panel, 1.2f);
    auto inner = plate.reduced (8.0f, 9.0f);
    const auto words = inner.removeFromBottom (11.0f).withX (plate.getX() + 2.0f).withWidth (plate.getWidth() - 4.0f);
    inner.removeFromBottom (5.0f);
    const auto ink = colours::text.withAlpha (colours::lightTheme ? 0.72f : 0.62f);
    const auto mark = juce::Rectangle<float> (treeMarkWidth, treeMarkHeight).withCentre (inner.getCentre())
                          * juce::jmin (inner.getWidth() / treeMarkWidth, inner.getHeight() / treeMarkHeight);
    drawPluginMark (g, mark.withCentre (inner.getCentre()), ink, relief::on() ? relief::amount() : 0.0f);
    g.setColour (ink);
    g.setFont (juce::Font (juce::FontOptions (7.0f, juce::Font::bold)).withExtraKerningFactor (0.16f));
    g.drawFittedText ("TONKORI", words.toNearestInt(), juce::Justification::centred, 1, 0.7f);
}

void Mixer::rebuild()
{
    // the desk unless the Classic Console is on: one or the other, never both
    const bool wantDesk = ! vs.consoleView;
    if (wantDesk)
    {
        channelStrips.clear();
        master = nullptr;
        shownConsole = vs.consoleView;
        shown = tonkori::groups::mixerTracks (vs.edit);
        viewport.setVisible (false);
        addBus.setVisible (false);
        if (deskView == nullptr) { deskView = std::make_unique<DeskLayout> (vs); deskView->setRobotRoom (deskRoomForRobot); addAndMakeVisible (*deskView); }
        else deskView->rebuild();
        resized();
        repaint();
        return;
    }
    deskView = nullptr;
    viewport.setVisible (true);
    addBus.setVisible (true);
    channelStrips.clear();
    shown = tonkori::groups::mixerTracks (vs.edit);       // a folded group shows its own strip only; basic folders none
    shownConsole = vs.consoleView;
    if (vs.consoleView)
        for (auto* t : shown)
            if (! vs.tracksAsOpened.contains (t->itemID))        // a session just opened is left as it was saved (run 177)
                console::preload (*t);                              // a track added in the console view gets its modules (in the step that added it)
    for (int i = 0; i < shown.size(); ++i)
    {
        strips.addAndMakeVisible (channelStrips.add (new ChannelStrip (vs, shown[i], i)));
        channelStrips.getLast()->tagForRobot();
    }
    {
        int ins = 0, sends = 0;                                    // the rows line up across strips from the start
        for (auto* st : channelStrips) { ins = juce::jmax (ins, st->numInserts()); sends = juce::jmax (sends, st->numSends()); }
        for (auto* st : channelStrips) st->setRows (ins, sends);
    }

    if (master == nullptr)
    {
        master = std::make_unique<ChannelStrip> (vs, nullptr, 0);
        addAndMakeVisible (*master);
    }
    resized();
    repaint();                                  // the badge comes and goes with the console
}

void Mixer::resized()
{
    if (deskView != nullptr)
    {
        // Window > Text Size grows the whole desk: drawn larger, laid out in the same points
        shownGrowth = tonkori::ui::desk::growth();
        deskView->setTransform (juce::AffineTransform::scale (shownGrowth));
        deskView->setBounds (0, 0, (int) std::ceil ((float) getWidth() / shownGrowth), (int) std::ceil ((float) getHeight() / shownGrowth));
        return;
    }
    auto r = getLocalBounds().withTrimmedTop (1);
    const int stripW = vs.consoleView ? measure::strip + 18 : measure::strip;     // 86, blue ladder; a long strip is 104
    if (master) master->setBounds (r.removeFromRight (measure::red[7] + 8).withTrimmedLeft (8));        // 113, red ladder: room for the VU
    auto column = r.removeFromRight (vs.consoleView ? 64 : 54);
    addBus.setBounds (column.withSizeKeepingCentre (48, 22).withY (6));
    badge = column.withTrimmedTop (40).withTrimmedBottom (14).removeFromBottom (juce::jmin (112, column.getHeight() - 60)).reduced (5, 0);
    viewport.setBounds (r);
    // long strips are as tall as their knobs need; when the mixer is shorter, they scroll up and down as well as across
    shownLongHeight = vs.consoleView ? longestStrip() : 0;
    const int bar = viewport.getScrollBarThickness();
    const bool across = channelStrips.size() * stripW > r.getWidth() - (shownLongHeight > r.getHeight() ? bar : 0);
    const int room = r.getHeight() - (across ? bar : 0);
    const bool upDown = shownLongHeight > room;
    strips.setSize (juce::jmax (r.getWidth() - (upDown ? bar : 0), channelStrips.size() * stripW), juce::jmax (room, shownLongHeight));
    for (int i = 0; i < channelStrips.size(); ++i)
        channelStrips[i]->setBounds (i * stripW, 0, stripW, strips.getHeight());
}

int Mixer::longestStrip() const
{
    int h = 0;
    for (auto* s : channelStrips) h = juce::jmax (h, s->longHeightNeeded());
    return h;
}

int Mixer::consoleHeightNeeded() const
{
    // the strips, the trimmed top line and a scroll bar's room across
    return longestStrip() + 1 + viewport.getScrollBarThickness();
}

void Mixer::timerCallback()
{
    if (! isShowing())
    {
        if (++hiddenTicks % 15 == 0)                               // twice a second
        {
            for (auto* s : channelStrips) s->letGoOfRemoved();
            if (master) master->letGoOfRemoved();
            if (deskView != nullptr) deskView->letGoOfRemoved();
        }
        return;
    }
    // (a track now shown as a bus belongs in the other row, with a strip of the other kind)
    auto ofTheOtherKind = [] (auto& all) { for (auto* s : all) if (s->isOfTheOtherKind()) return true; return false; };
    if (tonkori::groups::mixerTracks (vs.edit) != shown || vs.consoleView != shownConsole
        || ofTheOtherKind (channelStrips) || (deskView != nullptr && ofTheOtherKind (deskView->allStrips()))) rebuild();
    else if (deskView != nullptr && tonkori::ui::desk::growth() != shownGrowth) resized();
    if (deskView != nullptr) { deskView->tick(); return; }
    for (auto* s : channelStrips) s->update();
    if (master) master->update();
    int ins = 0, sends = 0;
    for (auto* s : channelStrips) { ins = juce::jmax (ins, s->numInserts()); sends = juce::jmax (sends, s->numSends()); }
    for (auto* s : channelStrips) s->setRows (ins, sends);
    if (vs.consoleView && longestStrip() != shownLongHeight) resized();      // a row added or the text size changed
}

bool chooseForModule (juce::Component& module, const juce::String& processorId)
{
    if (auto* m = dynamic_cast<ConsoleModule*> (&module)) return m->choose (processorId);
    return false;
}

void toggleModule (juce::Component& module)
{
    if (auto* m = dynamic_cast<ConsoleModule*> (&module)) m->toggleIn();
}
}
