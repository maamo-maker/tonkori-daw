// Included by EngineSelfTest.cpp. Where a file dialog starts, and what an export is called (group 200): the owner,
// 20 Dec, "File saving should open the project folder of the present project, not the default Tonkori folder" and "If I
// change the mix name it shouldn't keep the previous name before the export". Written before the fix.

namespace dialogfolderstest
{
    namespace dl = tonkori::dialogs;

    inline void tests (const juce::File& dir)
    {
        const auto root = dir.getChildFile ("dialog-folders");
        root.deleteRecursively();
        const auto project = root.getChildFile ("Album").getChildFile ("Song One");
        project.createDirectory();
        const auto session = project.getChildFile ("Song One.tki");
        session.replaceWithText ("<EDIT/>");
        const auto last = root.getChildFile ("Elsewhere");
        last.createDirectory();
        const auto tonkoriFolder = root.getChildFile ("Tonkori DAW").getChildFile ("Sessions");

        check (dl::startFolder (session, last, tonkoriFolder) == project,
               "Dialogs: a save, open or export dialog starts in the open session's folder (" + dl::startFolder (session, last, tonkoriFolder).getFileName() + ")");
        check (dl::startFolder ({}, last, tonkoriFolder) == last, "Dialogs: a session never saved starts where the last dialog was");
        check (dl::startFolder ({}, {}, tonkoriFolder) == tonkoriFolder, "Dialogs: with neither, Tonkori's own folder");

        // Save As to a new name: exports follow it, whatever name the session was first given
        const auto renamed = project.getChildFile ("Song One (alt mix).tki");
        check (dl::exportName (renamed, "Song One") == "Song One (alt mix)", "Export name: after Save As, the new name ('" + dl::exportName (renamed, "Song One") + "')");
        check (dl::exportName ({}, "Kept") == "Kept" && dl::exportName ({}, {}) == "Untitled", "Export name: without a file, the name kept in the session, else Untitled");
        // the title written into the file is the name typed in the dialog
        check (dl::titleFor (project.getChildFile ("Final master v3.wav")) == "Final master v3", "Export title: the name given in the dialog ('" + dl::titleFor (project.getChildFile ("Final master v3.wav")) + "')");
    }
}
