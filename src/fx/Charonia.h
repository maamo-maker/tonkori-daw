#pragma once

#include "Donax.h"

/*  Charonia, the plug-in: the brass. It is Donax with other instruments in its hands (winds/ plays both): a piccolo trumpet, a
    trumpet, a horn, a trombone, a bass trombone, a tuba and a contrabass tuba, with mutes, rips and swells.

    charonia: the triton, a sea snail whose shell is the oldest trumpet there is. */

namespace tonkori::fx
{
    class Charonia : public Donax
    {
    public:
        Charonia();
        static Info info();
        static Layout layout() { return layoutOf (brass()); }
        static const WindFamily& brass();
        std::unique_ptr<juce::Component> createPanel() override;
    };
}
