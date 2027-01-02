#include "Charonia.h"
#include "FxProcessors.h"

/*  Charonia: what it is (Charonia.h). Donax' processor does the rest; CharoniaPanel.cpp is its window. */

namespace tonkori::fx
{
    namespace ch = winds;

    const WindFamily& Charonia::brass()
    {
        static const WindFamily f { ch::numWoodwinds, ch::numBrass, 1,
            { ch::legato, ch::longNotes, ch::portato, ch::accent, ch::fortepiano, ch::swell, ch::flutter, ch::growl, ch::trill, ch::staccato, ch::doubleTongue, ch::glissando, ch::rip, ch::fall },
            { "Legato", "Long", "Portato", "Marcato", "Fortepiano", "Swell", "Flutter tongue", "Growl", "Lip trill", "Staccato", "Double tongue", "Glissando", "Rip", "Fall" }, true };
        return f;
    }

    Info Charonia::info()
    {
        Info i { "inst.charonia", "Charonia", "Instruments", "Tonkori original", "Seven brass instruments, from piccolo trumpet to contrabass tuba, a soloist or several, in a room or alone" };
        i.kind = Info::Kind::instrument; i.libraryCategory = "Winds & Brass"; i.titleTail = "brass: trumpets, horn, trombones, tubas";
        i.hasInOut = true; i.width = 1160; i.height = 664;
        return i;
    }

    Charonia::Charonia() : Donax (info(), layout(), brass()) {}

    std::unique_ptr<Processor> makeCharonia() { return std::make_unique<Charonia>(); }
    Info charoniaInfo()                       { return Charonia::info(); }
}
