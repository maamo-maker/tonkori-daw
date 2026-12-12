#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "ActionsWindow.h"

/*  Actions > Script Console: write a script, run it, keep it.

    The script at the top (JavaScript; docs/EXTENSIONS.md has the API), Run (Cmd-Return) and Stop, Save and Save As
    (scripts are kept in the Scripts folder, and each is then an action with a key of its own), Open to load one of
    them, Delete. Below: what scripts, macros and extensions logged, and how each run ended. Nothing leaves the Mac. */

namespace tonkori::ui
{
    class ScriptConsole : public juce::Component, private juce::Timer
    {
    public:
        static juce::String starter()
        {
            return "// A script. tonkori.run (id, values) runs any action by its ID (Window > Actions List shows them),\n"
                   "// tonkori.runMacro (name) a macro, tonkori.tool (name, values) a session tool. docs/EXTENSIONS.md has the rest.\n"
                   "const session = tonkori.session ();\n"
                   "tonkori.log (\"This session has \" + session.tracks.length + \" tracks at \" + session.tempo_bpm + \" BPM\");\n";
        }

        explicit ScriptConsole (tonkori::script::Scripting& s, std::function<void (const juce::String&)> say = {})
            : scripting (s), message (std::move (say)), editor (document, &tokeniser)
        {
            setComponentID ("script.console");
            editor.setFont (mono (13.0f));
            editor.setTabSize (2, true);
            editor.setColour (juce::CodeEditorComponent::backgroundColourId, colours::bg);
            editor.setColour (juce::CodeEditorComponent::defaultTextColourId, colours::text);
            editor.setColour (juce::CodeEditorComponent::lineNumberBackgroundId, colours::panel);
            editor.setColour (juce::CodeEditorComponent::lineNumberTextId, colours::textFaint);
            editor.setColour (juce::CaretComponent::caretColourId, colours::text);
            editor.setColour (juce::CodeEditorComponent::highlightColourId, colours::panelHi);
            addAndMakeVisible (editor);
            output.setMultiLine (true);
            output.setReadOnly (true);
            output.setScrollbarsShown (true);
            output.setFont (mono (12.0f));
            output.setColour (juce::TextEditor::backgroundColourId, colours::panel);
            output.setColour (juce::TextEditor::textColourId, colours::textDim);
            addAndMakeVisible (output);
            name.setFont (font (13.0f, true));
            addAndMakeVisible (name);
            for (auto* b : { &runButton, &stopButton, &saveButton, &saveAsButton, &openButton, &newButton, &deleteButton, &clearButton })
                addAndMakeVisible (b);
            runButton.setButtonText ("Run");           runButton.onClick = [this] { run(); };
            runButton.setTooltip ("Cmd-Return");
            stopButton.setButtonText ("Stop");         stopButton.onClick = [this] { scripting.stop(); };
            saveButton.setButtonText ("Save");         saveButton.onClick = [this] { save (current); };
            saveAsButton.setButtonText ("Save As..."); saveAsButton.onClick = [this] { saveAs(); };
            openButton.setButtonText ("Open");         openButton.onClick = [this] { showOpenMenu(); };
            newButton.setButtonText ("New");           newButton.onClick = [this] { open ({}); };
            deleteButton.setButtonText ("Delete...");  deleteButton.onClick = [this] { deleteCurrent(); };
            clearButton.setButtonText ("Clear");       clearButton.onClick = [this] { scripting.clearLog(); };
            listener.fn = [this] { refreshOutput(); };
            scripting.addChangeListener (&listener);
            editor.addKeyListener (&runKey);
            runKey.fn = [this] { run(); };
            open ({});
            refreshOutput();
            startTimerHz (4);
            setSize (820, 620);
        }

        ~ScriptConsole() override
        {
            editor.removeKeyListener (&runKey);
            scripting.removeChangeListener (&listener);
        }

        /** Loads a script from the Scripts folder (empty: a new one). */
        void open (const juce::String& scriptName)
        {
            current = scriptName;
            document.replaceAllContent (scriptName.isNotEmpty() && scripting.scripts.exists (scriptName) ? scripting.scripts.read (scriptName) : starter());
            document.clearUndoHistory();
            document.setSavePoint();
            updateName();
        }

        juce::String text() const        { return document.getAllContent(); }
        void setText (const juce::String& t) { document.replaceAllContent (t); }
        juce::String outputText() const  { return output.getText(); }

        void run()
        {
            const auto label = current.isNotEmpty() ? "Script " + current : juce::String ("Script Console");
            scripting.log ("-- " + label);
            scripting.runCode (text(), label);
        }

        bool save (const juce::String& asName)
        {
            if (asName.isEmpty()) { saveAs(); return false; }
            juce::String error;
            if (! scripting.saveScript (asName, text(), error)) { say (error); return false; }
            current = asName;
            document.setSavePoint();
            updateName();
            say ("Saved " + asName + ".js in the Scripts folder; it is an action now (Actions > Scripts, Window > Actions List)");
            return true;
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8);
            auto top = r.removeFromTop (26);
            for (auto* b : { &deleteButton, &openButton, &newButton, &saveAsButton, &saveButton, &stopButton, &runButton })
            {
                b->setBounds (top.removeFromRight (b == &saveAsButton || b == &deleteButton ? 84 : 64));
                top.removeFromRight (4);
            }
            name.setBounds (top);
            r.removeFromTop (6);
            auto bottom = r.removeFromBottom (juce::jmax (140, r.getHeight() / 3));
            r.removeFromBottom (6);
            editor.setBounds (r);
            auto bar = bottom.removeFromTop (22);
            clearButton.setBounds (bar.removeFromRight (64));
            bottom.removeFromTop (4);
            output.setBounds (bottom);
        }

    private:
        tonkori::script::Scripting& scripting;
        std::function<void (const juce::String&)> message;
        juce::CodeDocument document;
        juce::CPlusPlusCodeTokeniser tokeniser;            // close enough for JavaScript's keywords, strings and comments
        juce::CodeEditorComponent editor;
        juce::TextEditor output;
        juce::Label name;
        juce::TextButton runButton, stopButton, saveButton, saveAsButton, openButton, newButton, deleteButton, clearButton;
        actionsui::OnChange listener;
        juce::String current;
        int shownLines = -1;

        struct RunKey : juce::KeyListener
        {
            std::function<void()> fn;
            bool keyPressed (const juce::KeyPress& k, juce::Component*) override
            {
                if (k == juce::KeyPress (juce::KeyPress::returnKey, juce::ModifierKeys::commandModifier, 0)) { if (fn) fn(); return true; }
                return false;
            }
        } runKey;

        void say (const juce::String& m) { if (message) message (m); scripting.log (m); }

        void updateName()
        {
            name.setText ((current.isNotEmpty() ? current + ".js" : juce::String ("New script (not saved)")) + (document.hasChangedSinceSavePoint() ? "  *" : ""), juce::dontSendNotification);
        }

        void timerCallback() override
        {
            updateName();
            stopButton.setEnabled (scripting.isBusy());
            deleteButton.setEnabled (current.isNotEmpty());
        }

        void refreshOutput()
        {
            const auto lines = scripting.logLines();
            if (lines.size() == shownLines) return;
            shownLines = lines.size();
            output.setText (lines.joinIntoString ("\n"), false);
            output.moveCaretToEnd();
        }

        void saveAs()
        {
            auto* aw = new juce::AlertWindow ("Save the script", "Its name is its file's (in the Scripts folder) and the action's.", juce::MessageBoxIconType::NoIcon, this);
            aw->addTextEditor ("name", current.isNotEmpty() ? current : juce::String ("My script"));
            aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
            {
                if (r == 1) save (aw->getTextEditorContents ("name").trim());
            }), true);
        }

        void showOpenMenu()
        {
            juce::PopupMenu m;
            const auto names = scripting.scripts.names();
            for (auto& n : names) m.addItem (n, [this, n] { open (n); });
            if (names.isEmpty()) m.addItem ("No scripts yet: Save one", false, false, nullptr);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&openButton));
        }

        void deleteCurrent()
        {
            if (current.isEmpty()) return;
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Delete the script?", current + ".js goes from the Scripts folder, and its action and key with it.",
                "Delete", "Cancel", this, juce::ModalCallbackFunction::create ([this] (int r)
                {
                    if (r == 0) return;
                    scripting.removeScript (current);
                    open ({});
                }));
        }
    };
}
