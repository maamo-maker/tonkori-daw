#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../script/Scripting.h"

/*  Window > Actions List (Ctrl-Opt-Cmd-A): every action in one list, as Reaper's Action List has it.

    The list: every menu command, the session tools, the macros, the scripts and the extensions' actions, with their
    category, ID and keys; type to filter by any of them (a key too, as Cmd-T). Run runs the chosen one; Key... gives it
    a key (and says which action had that key, which then loses it); Remove Keys takes its keys away.

    Macros: Record Macro starts the recorder (every action run by hand is then a step) and stops it; New Macro starts an
    empty one. A macro chosen in the list opens below it: its steps in order, each with the values it runs with.
    Add Selected Action puts the action chosen above at its end; Values... sets a step's values (what its dialog would
    ask for); Up, Down and Remove reorder it; Save keeps it; Run runs it. Scripts: New Script and Edit Script open the
    Script Console. */

namespace tonkori::ui
{
    namespace actionsui
    {
        namespace sc = tonkori::script;

        /** Calls fn when the broadcaster changes. */
        struct OnChange : juce::ChangeListener
        {
            std::function<void()> fn;
            void changeListenerCallback (juce::ChangeBroadcaster*) override { if (fn) fn(); }
        };

        /** Asks for a step's or a tool's values: one box per value it takes, or the values as JSON when it names none. */
        inline void askValues (juce::Component* parent, const juce::String& title, const juce::StringArray& names, const juce::var& current,
                               std::function<void (juce::var)> done)
        {
            auto* aw = new juce::AlertWindow (title, names.isEmpty() ? juce::String ("The values, as JSON: { \"name\": \"Lead\" }") : juce::String ("Leave a box empty to leave that value out."),
                                              juce::MessageBoxIconType::NoIcon, parent);
            if (names.isEmpty())
                aw->addTextEditor ("json", current.isObject() ? juce::JSON::toString (current, true) : juce::String ("{}"), "Values");
            else
                for (auto& n : names)
                    aw->addTextEditor (n, current.hasProperty (n) ? current[juce::Identifier (n)].toString() : juce::String(), n);
            aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([aw, names, done] (int r)
            {
                if (r == 0) return;
                if (names.isEmpty())
                {
                    done (juce::JSON::parse (aw->getTextEditorContents ("json")));
                    return;
                }
                auto* o = new juce::DynamicObject();
                for (auto& n : names)
                {
                    const auto t = aw->getTextEditorContents (n).trim();
                    if (t.isEmpty()) continue;
                    if (t == "true" || t == "false") o->setProperty (n, t == "true");
                    else if (t.containsOnly ("-0123456789.") && t.containsAnyOf ("0123456789") && ! t.startsWith ("0") ) o->setProperty (n, t.containsChar ('.') ? juce::var (t.getDoubleValue()) : juce::var (t.getIntValue()));
                    else o->setProperty (n, t);
                }
                done (juce::var (o));
            }), true);
        }

        /** "name=Lead, bits=24" */
        inline juce::String valuesText (const juce::var& v)
        {
            juce::StringArray parts;
            if (auto* o = v.getDynamicObject())
                for (auto& p : o->getProperties()) parts.add (p.name.toString() + "=" + (p.value.isString() ? p.value.toString() : juce::JSON::toString (p.value, true)));
            return parts.joinIntoString (", ");
        }

        //==============================================================================
        /** Press a key; says which action has it now. */
        class KeyCatcher : public juce::Component
        {
        public:
            KeyCatcher (const juce::String& actionName, std::function<juce::String (const juce::KeyPress&)> ownerOf, std::function<void (juce::KeyPress)> assign)
                : owner (std::move (ownerOf)), onAssign (std::move (assign))
            {
                what.setText ("Press the key for " + actionName, juce::dontSendNotification);
                what.setFont (font (13.0f, true));
                addAndMakeVisible (what);
                key.setFont (mono (18.0f));
                key.setJustificationType (juce::Justification::centred);
                key.setText ("...", juce::dontSendNotification);
                addAndMakeVisible (key);
                note.setFont (font (12.0f));
                note.setColour (juce::Label::textColourId, colours::textDim);
                addAndMakeVisible (note);
                ok.setButtonText ("Assign");
                ok.setEnabled (false);
                ok.onClick = [this] { if (onAssign && chosen.isValid()) onAssign (chosen); close(); };
                cancel.setButtonText ("Cancel");
                cancel.onClick = [this] { close(); };
                ok.setWantsKeyboardFocus (false);
                cancel.setWantsKeyboardFocus (false);
                addAndMakeVisible (ok);
                addAndMakeVisible (cancel);
                setWantsKeyboardFocus (true);
                setSize (420, 170);
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (12);
                what.setBounds (r.removeFromTop (22));
                key.setBounds (r.removeFromTop (40));
                note.setBounds (r.removeFromTop (36));
                auto b = r.removeFromBottom (28);
                cancel.setBounds (b.removeFromRight (90));
                b.removeFromRight (8);
                ok.setBounds (b.removeFromRight (90));
            }
            void parentHierarchyChanged() override { juce::Timer::callAfterDelay (50, [safe = juce::Component::SafePointer<KeyCatcher> (this)] { if (safe) safe->grabKeyboardFocus(); }); }
            bool keyPressed (const juce::KeyPress& k) override
            {
                if (k == juce::KeyPress (juce::KeyPress::escapeKey) && ! chosen.isValid()) { close(); return true; }
                chosen = k;
                key.setText (k.getTextDescriptionWithIcons(), juce::dontSendNotification);
                const auto o = owner ? owner (k) : juce::String();
                note.setText (o.isEmpty() ? juce::String ("No other action has this key.") : "Now " + o + "'s key: Assign takes it from " + o + ".", juce::dontSendNotification);
                note.setColour (juce::Label::textColourId, o.isEmpty() ? colours::textDim : colours::warn);
                ok.setEnabled (true);
                return true;
            }
            /** For the robot: as if this key were pressed, then Assign. */
            void press (const juce::KeyPress& k) { keyPressed (k); ok.triggerClick(); }

        private:
            std::function<juce::String (const juce::KeyPress&)> owner;
            std::function<void (juce::KeyPress)> onAssign;
            juce::Label what, key, note;
            juce::TextButton ok, cancel;
            juce::KeyPress chosen;
            void close() { if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->exitModalState (0); }
        };

        //==============================================================================
        class Panel : public juce::Component, private juce::TableListBoxModel, private juce::Timer
        {
        public:
            struct Host
            {
                std::function<juce::String (juce::CommandID)> keysText;                 // a command's keys, as text
                std::function<juce::String (const juce::KeyPress&)> ownerOf;            // the action that has a key now ("" if none)
                std::function<void (juce::CommandID, const juce::KeyPress&)> assignKey; // the key becomes this command's alone
                std::function<void (juce::CommandID)> clearKeys;
                std::function<void (const sc::ActionInfo&, const juce::var& values)> run;
                std::function<void()> toggleRecording;
                std::function<void (const juce::String& scriptName)> openScript;
                std::function<void (const juce::String&)> message;
            };

            Panel (sc::Scripting& s, Host h) : scripting (s), host (std::move (h))
            {
                setComponentID ("actions.panel");
                filterBox.setTextToShowWhenEmpty ("Filter: a name, category, ID or key (as Cmd-T)", colours::textFaint);
                filterBox.onTextChange = [this] { refilter(); };
                filterBox.onReturnKey = [this] { runChosen(); };
                addAndMakeVisible (filterBox);
                for (auto* b : { &runButton, &keyButton, &clearKeyButton, &recordButton, &newMacroButton, &renameMacroButton, &deleteMacroButton,
                                 &newScriptButton, &editScriptButton, &addStepButton, &valuesButton, &upButton, &downButton, &removeStepButton,
                                 &runMacroButton, &saveMacroButton, &closeMacroButton })
                    addAndMakeVisible (b);
                runButton.setButtonText ("Run");                runButton.onClick = [this] { runChosen(); };
                keyButton.setButtonText ("Key...");             keyButton.onClick = [this] { assignKeyToChosen(); };
                clearKeyButton.setButtonText ("Remove Keys");   clearKeyButton.onClick = [this] { if (auto a = chosen(); a && a->command != 0 && host.clearKeys) { host.clearKeys (a->command); table.repaint(); } };
                recordButton.onClick = [this] { if (host.toggleRecording) host.toggleRecording(); updateButtons(); };
                newMacroButton.setButtonText ("New Macro");     newMacroButton.onClick = [this] { newMacro(); };
                renameMacroButton.setButtonText ("Rename...");  renameMacroButton.onClick = [this] { renameMacro(); };
                deleteMacroButton.setButtonText ("Delete...");  deleteMacroButton.onClick = [this] { deleteChosen(); };
                newScriptButton.setButtonText ("New Script");   newScriptButton.onClick = [this] { if (host.openScript) host.openScript ({}); };
                editScriptButton.setButtonText ("Edit Script"); editScriptButton.onClick = [this] { if (auto a = chosen(); a && a->kind == sc::Kind::script && host.openScript) host.openScript (a->name); };
                addStepButton.setButtonText ("Add Selected Action"); addStepButton.onClick = [this] { addChosenAsStep(); };
                valuesButton.setButtonText ("Values...");       valuesButton.onClick = [this] { editStepValues(); };
                upButton.setButtonText ("Up");                  upButton.onClick = [this] { moveStep (-1); };
                downButton.setButtonText ("Down");              downButton.onClick = [this] { moveStep (1); };
                removeStepButton.setButtonText ("Remove");      removeStepButton.onClick = [this] { removeStep(); };
                runMacroButton.setButtonText ("Run");           runMacroButton.onClick = [this] { if (editing) { saveEditing(); scripting.run (editing->actionId()); } };
                saveMacroButton.setButtonText ("Save");         saveMacroButton.onClick = [this] { saveEditing(); };
                closeMacroButton.setButtonText ("Close");       closeMacroButton.onClick = [this] { editing.reset(); resized(); updateButtons(); };

                table.setModel (this);
                table.setComponentID ("actions.table");
                auto& hd = table.getHeader();
                hd.addColumn ("Action", 1, 300);
                hd.addColumn ("Category", 2, 120);
                hd.addColumn ("ID", 3, 250);
                hd.addColumn ("Keys", 4, 150);
                table.setColour (juce::ListBox::backgroundColourId, colours::bg);
                table.setRowHeight (22);
                table.setMultipleSelectionEnabled (false);
                addAndMakeVisible (table);

                steps.setModel (&stepsModel);
                steps.setRowHeight (22);
                steps.setColour (juce::ListBox::backgroundColourId, colours::bg);
                addChildComponent (steps);
                macroTitle.setFont (font (13.0f, true));
                addChildComponent (macroTitle);
                status.setFont (font (11.5f));
                status.setColour (juce::Label::textColourId, colours::textFaint);
                addAndMakeVisible (status);

                listener.fn = [this] { reload(); };
                scripting.addChangeListener (&listener);
                reload();
                startTimerHz (2);
                setSize (960, 640);
            }

            ~Panel() override
            {
                scripting.removeChangeListener (&listener);
                table.setModel (nullptr);
                steps.setModel (nullptr);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (8);
                status.setBounds (r.removeFromBottom (20));
                auto top = r.removeFromTop (26);
                for (auto* b : { &clearKeyButton, &keyButton, &runButton })
                {
                    b->setBounds (top.removeFromRight (b == &clearKeyButton ? 110 : 80));
                    top.removeFromRight (6);
                }
                filterBox.setBounds (top);
                r.removeFromTop (6);
                if (editing)
                {
                    auto bottom = r.removeFromBottom (230);
                    r.removeFromBottom (6);
                    auto bar = bottom.removeFromTop (26);
                    macroTitle.setBounds (bar.removeFromLeft (260));
                    for (auto* b : { &closeMacroButton, &saveMacroButton, &runMacroButton, &removeStepButton, &downButton, &upButton, &valuesButton, &addStepButton })
                    {
                        b->setBounds (bar.removeFromRight (b == &addStepButton ? 150 : (b == &valuesButton ? 80 : 64)));
                        bar.removeFromRight (4);
                    }
                    bottom.removeFromTop (4);
                    steps.setBounds (bottom);
                }
                steps.setVisible (editing.has_value());
                macroTitle.setVisible (editing.has_value());
                for (auto* b : { &addStepButton, &valuesButton, &upButton, &downButton, &removeStepButton, &runMacroButton, &saveMacroButton, &closeMacroButton })
                    b->setVisible (editing.has_value());
                auto bar = r.removeFromBottom (26);
                r.removeFromBottom (6);
                for (auto* b : { &recordButton, &newMacroButton, &renameMacroButton, &deleteMacroButton })
                {
                    b->setBounds (bar.removeFromLeft (b == &recordButton ? 160 : 100));
                    bar.removeFromLeft (6);
                }
                for (auto* b : { &editScriptButton, &newScriptButton })
                {
                    b->setBounds (bar.removeFromRight (100));
                    bar.removeFromRight (6);
                }
                table.setBounds (r);
            }

            void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

            //==============================================================================
            // for the robot and the self-test
            void setFilter (const juce::String& t)    { filterBox.setText (t, juce::dontSendNotification); refilter(); }
            int rowsShown() const                     { return (int) shown.size(); }
            bool choose (const juce::String& id)
            {
                for (size_t i = 0; i < shown.size(); ++i) if (shown[i].id == id) { table.selectRow ((int) i); return true; }
                return false;
            }
            std::optional<sc::ActionInfo> chosen() const
            {
                const int row = table.getSelectedRow();
                if (row < 0 || row >= (int) shown.size()) return {};
                return shown[(size_t) row];
            }
            juce::String keysShownFor (const juce::String& id) const
            {
                for (auto& a : all) if (a.id == id) return a.command != 0 && host.keysText ? host.keysText (a.command) : juce::String();
                return {};
            }
            void editMacro (const juce::String& uid)
            {
                if (auto* m = scripting.macros.findByUid (uid)) { editing = *m; selectedStep = -1; steps.updateContent(); resized(); updateButtons(); }
            }
            std::optional<sc::Macro> macroBeingEdited() const { return editing; }
            void addChosenAsStep()
            {
                auto a = chosen();
                if (! editing || ! a) return;
                if (a->kind == sc::Kind::macro && a->id == editing->actionId()) { say ("A macro cannot be a step of itself."); return; }
                editing->steps.push_back ({ a->id, {} });
                steps.updateContent();
                steps.selectRow ((int) editing->steps.size() - 1);
                steps.repaint();
                dirty = true;
                updateButtons();
            }
            void setStepValues (int index, const juce::var& v)
            {
                if (! editing || ! juce::isPositiveAndBelow (index, (int) editing->steps.size())) return;
                editing->steps[(size_t) index].values = v;
                dirty = true;
                steps.repaint();
            }
            bool saveEditing()
            {
                if (! editing) return false;
                juce::String error;
                if (! scripting.saveMacro (*editing, error)) { say (error); return false; }
                if (auto* m = scripting.macros.findByName (editing->name)) editing = *m;
                dirty = false;
                say ("Saved the macro " + editing->name);
                return true;
            }
            /** Key... on the chosen action, the dialog then pressed with k (the robot's way of pressing a key). */
            void assignKeyForTest (const juce::KeyPress& k)
            {
                assignKeyToChosen();
                if (auto* catcher = dynamic_cast<KeyCatcher*> (keyDialog.getComponent() != nullptr ? keyDialog->getContentComponent() : nullptr)) catcher->press (k);
            }

        private:
            sc::Scripting& scripting;
            Host host;
            OnChange listener;
            juce::TextEditor filterBox;
            juce::TextButton runButton, keyButton, clearKeyButton, recordButton, newMacroButton, renameMacroButton, deleteMacroButton,
                             newScriptButton, editScriptButton, addStepButton, valuesButton, upButton, downButton, removeStepButton,
                             runMacroButton, saveMacroButton, closeMacroButton;
            juce::TableListBox table;
            juce::ListBox steps;
            juce::Label macroTitle, status;
            std::vector<sc::ActionInfo> all, shown;
            std::optional<sc::Macro> editing;
            int selectedStep = -1;
            bool dirty = false;
            juce::Component::SafePointer<juce::DialogWindow> keyDialog;

            void say (const juce::String& m) { if (host.message) host.message (m); status.setText (m, juce::dontSendNotification); }

            void reload()
            {
                const auto keep = chosen();
                all = scripting.actions();
                refilter();
                if (keep) choose (keep->id);
                if (editing && scripting.macros.findByUid (editing->uid) == nullptr && ! editing->uid.isEmpty()) editing.reset();
                updateButtons();
                int macros = 0, scripts = 0, ext = 0;
                for (auto& a : all) { macros += a.kind == sc::Kind::macro; scripts += a.kind == sc::Kind::script; ext += a.kind == sc::Kind::extension; }
                status.setText (juce::String ((int) all.size()) + " actions: " + juce::String (macros) + (macros == 1 ? " macro, " : " macros, ") + juce::String (scripts)
                                + (scripts == 1 ? " script, " : " scripts, ") + juce::String (ext) + " extension actions. Double-click one to run it.", juce::dontSendNotification);
            }

            void refilter()
            {
                const auto f = filterBox.getText().trim();
                shown.clear();
                for (auto& a : all)
                {
                    const auto keys = a.command != 0 && host.keysText ? host.keysText (a.command) : juce::String();
                    if (f.isEmpty() || a.name.containsIgnoreCase (f) || a.id.containsIgnoreCase (f) || a.category.containsIgnoreCase (f) || keys.containsIgnoreCase (f))
                        shown.push_back (a);
                }
                table.updateContent();
                table.repaint();
                updateButtons();
            }

            void timerCallback() override
            {
                recordButton.setButtonText (scripting.recorder.isRecording() ? "Stop Recording (" + juce::String (scripting.recorder.size()) + ")" : juce::String ("Record Macro"));
                recordButton.setColour (juce::TextButton::buttonColourId, scripting.recorder.isRecording() ? colours::record : colours::panelHi);
                if (editing) macroTitle.setText ("Macro: " + editing->name + (dirty ? "  (not saved)" : ""), juce::dontSendNotification);
            }

            void updateButtons()
            {
                const auto a = chosen();
                runButton.setEnabled (a.has_value() && a->available);
                keyButton.setEnabled (a.has_value() && a->command != 0);
                clearKeyButton.setEnabled (a.has_value() && a->command != 0);
                renameMacroButton.setEnabled (a.has_value() && a->kind == sc::Kind::macro);
                deleteMacroButton.setEnabled (a.has_value() && (a->kind == sc::Kind::macro || a->kind == sc::Kind::script));
                editScriptButton.setEnabled (a.has_value() && a->kind == sc::Kind::script);
                addStepButton.setEnabled (editing.has_value() && a.has_value());
                valuesButton.setEnabled (editing.has_value() && juce::isPositiveAndBelow (selectedStep, editing ? (int) editing->steps.size() : 0));
                timerCallback();
            }

            void runChosen()
            {
                auto a = chosen();
                if (! a || ! a->available || ! host.run) return;
                if (a->kind == sc::Kind::tool)
                {
                    askValues (this, a->name, a->values, {}, [this, a] (juce::var v) { host.run (*a, v); });
                    return;
                }
                host.run (*a, {});
            }

            void assignKeyToChosen()
            {
                auto a = chosen();
                if (! a || a->command == 0) return;
                const auto id = a->command;
                juce::DialogWindow::LaunchOptions o;
                o.content.setOwned (new KeyCatcher (a->name, host.ownerOf, [this, id] (juce::KeyPress k)
                {
                    if (host.assignKey) host.assignKey (id, k);
                    reload();
                }));
                o.dialogTitle = "Key for an action";
                o.componentToCentreAround = this;
                o.useNativeTitleBar = true;
                o.resizable = false;
                o.escapeKeyTriggersCloseButton = false;
                keyDialog = o.launchAsync();
            }

            void newMacro()
            {
                sc::Macro m;
                m.name = scripting.macros.uniqueName ("Macro");
                editing = m;
                dirty = true;
                selectedStep = -1;
                steps.updateContent();
                resized();
                updateButtons();
                say ("A new macro: choose actions above and Add Selected Action, then Save");
            }

            void renameMacro()
            {
                auto a = chosen();
                if (! a || a->kind != sc::Kind::macro) return;
                auto* aw = new juce::AlertWindow ("Rename the macro", {}, juce::MessageBoxIconType::NoIcon, this);
                aw->addTextEditor ("name", a->name);
                aw->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
                aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                const auto uid = a->id.fromFirstOccurrenceOf ("macro.", false, false);
                aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, uid] (int r)
                {
                    if (r == 0) return;
                    juce::String error;
                    if (! scripting.renameMacro (uid, aw->getTextEditorContents ("name"), error)) say (error);
                    else if (editing && editing->uid == uid) editMacro (uid);
                }), true);
            }

            void deleteChosen()
            {
                auto a = chosen();
                if (! a || (a->kind != sc::Kind::macro && a->kind != sc::Kind::script)) return;
                const bool macro = a->kind == sc::Kind::macro;
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, macro ? "Delete the macro?" : "Delete the script?",
                    a->name + (macro ? " and its file go; a key given to it goes with it." : ".js goes from the Scripts folder."), "Delete", "Cancel", this,
                    juce::ModalCallbackFunction::create ([this, a, macro] (int r)
                    {
                        if (r == 0) return;
                        if (macro)
                        {
                            const auto uid = a->id.fromFirstOccurrenceOf ("macro.", false, false);
                            if (editing && editing->uid == uid) { editing.reset(); resized(); }
                            scripting.removeMacro (uid);
                        }
                        else scripting.removeScript (a->name);
                    }));
            }

            void editStepValues()
            {
                if (! editing || ! juce::isPositiveAndBelow (selectedStep, (int) editing->steps.size())) return;
                const auto step = editing->steps[(size_t) selectedStep];
                juce::StringArray names;
                for (auto& a : all) if (a.id == step.action) names = a.values;
                if (names.size() == 1 && names[0] == "values") names.clear();      // an extension's action: any values, as JSON
                const int index = selectedStep;
                askValues (this, "Values for step " + juce::String (index + 1), names, step.values, [this, index] (juce::var v) { setStepValues (index, v); });
            }

            void moveStep (int by)
            {
                if (! editing || ! juce::isPositiveAndBelow (selectedStep, (int) editing->steps.size())) return;
                const int to = selectedStep + by;
                if (! juce::isPositiveAndBelow (to, (int) editing->steps.size())) return;
                std::swap (editing->steps[(size_t) selectedStep], editing->steps[(size_t) to]);
                selectedStep = to;
                steps.selectRow (to);
                steps.repaint();
                dirty = true;
            }

            void removeStep()
            {
                if (! editing || ! juce::isPositiveAndBelow (selectedStep, (int) editing->steps.size())) return;
                editing->steps.erase (editing->steps.begin() + selectedStep);
                selectedStep = juce::jmin (selectedStep, (int) editing->steps.size() - 1);
                steps.updateContent();
                steps.selectRow (selectedStep);
                dirty = true;
            }

            juce::String nameOf (const juce::String& id) const
            {
                for (auto& a : all) if (a.id == id) return a.name;
                return id + "  (missing)";
            }

            // the actions table
            int getNumRows() override { return (int) shown.size(); }
            void paintRowBackground (juce::Graphics& g, int row, int, int, bool selected) override
            {
                g.fillAll (selected ? colours::panelHi : (row % 2 ? colours::lane : colours::laneAlt));
            }
            void paintCell (juce::Graphics& g, int row, int column, int w, int h, bool) override
            {
                if (row >= (int) shown.size()) return;
                const auto& a = shown[(size_t) row];
                juce::String text;
                switch (column)
                {
                    case 1: text = a.name + (a.available ? juce::String() : "  (not loaded)"); break;
                    case 2: text = a.category; break;
                    case 3: text = a.id; break;
                    case 4: text = a.command != 0 && host.keysText ? host.keysText (a.command) : juce::String(); break;
                    default: break;
                }
                g.setColour (a.available ? (column == 3 ? colours::textDim : colours::text) : colours::textFaint);
                g.setFont (column == 3 || column == 4 ? mono (11.5f) : font (12.0f));
                g.drawText (text, 6, 0, w - 8, h, juce::Justification::centredLeft, true);
            }
            void cellDoubleClicked (int row, int, const juce::MouseEvent&) override
            {
                table.selectRow (row);
                if (row >= 0 && row < (int) shown.size() && shown[(size_t) row].kind == sc::Kind::macro && editing.has_value()) { addChosenAsStep(); return; }
                runChosen();
            }
            void cellClicked (int row, int, const juce::MouseEvent&) override
            {
                if (row >= 0 && row < (int) shown.size() && shown[(size_t) row].kind == sc::Kind::macro && ! (editing && dirty))
                    editMacro (shown[(size_t) row].id.fromFirstOccurrenceOf ("macro.", false, false));
                updateButtons();
            }
            void selectedRowsChanged (int) override { updateButtons(); }

            // the macro's steps
            void paintStep (int row, juce::Graphics& g, int w, int h, bool selected)
            {
                g.fillAll (selected ? colours::panelHi : (row % 2 ? colours::lane : colours::laneAlt));
                if (! editing || row >= (int) editing->steps.size()) return;
                const auto& s = editing->steps[(size_t) row];
                const auto values = valuesText (s.values);
                g.setColour (colours::text);
                g.setFont (font (12.0f));
                g.drawText (juce::String (row + 1) + ".  " + nameOf (s.action) + (values.isNotEmpty() ? "     " + values : juce::String()), 6, 0, w - 8, h,
                            juce::Justification::centredLeft, true);
            }

            /** The steps list's model (the table above has the panel's own). */
            struct StepsModel : juce::ListBoxModel
            {
                explicit StepsModel (Panel& x) : p (x) {}
                int getNumRows() override { return p.editing ? (int) p.editing->steps.size() : 0; }
                void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override { p.paintStep (row, g, w, h, selected); }
                void selectedRowsChanged (int) override { p.selectedStep = p.steps.getSelectedRow(); p.updateButtons(); }
                void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { p.selectedStep = row; p.editStepValues(); }
                Panel& p;
            } stepsModel { *this };
        };
    }
}
