// Included by EngineSelfTest.cpp. Robots on main (14 December): Separate Stems writes MIDI only for a part you can
// hear (group 200).
//
// The MIDI robot separates a tonal phrase with the 4-stem model and asks for MIDI. The melody lands in Other; the
// Drums stem holds only bleed. A stem was given MIDI when it held at least a thousandth of the clip's energy (30 dB
// under it), and on the build Mac the Drums bleed sat right at that line: in some runs it passed and became a Drums
// MIDI track of false hits (runs 167 and 193: 315 notes against 8). A part worth writing down is one you can hear in
// the clip, so a stem is now measured against the clip's strongest stem: within 20 dB of it.

#include "../src/stems/SeparateStems.h"

namespace stemmiditest
{
    inline double fromDb (double db) { return std::pow (10.0, db / 10.0); }     // energies: 10 dB a decade

    inline void tests()
    {
        namespace st = tonkori::stems;
        const double clip = 1.0;
        // the robot's phrase: Other carries the melody (1 dB under the clip), Drums only bleed
        check (! st::worthMidi (fromDb (-27.0), fromDb (-1.0), clip),
               "Separate Stems: Drums bleed 27 dB under the clip (26 dB under the melody's stem) gets no MIDI");
        check (! st::worthMidi (fromDb (-29.5), fromDb (-1.0), clip),
               "Separate Stems: bleed right at the old line (29.5 dB under the clip) gets no MIDI, whichever side of it a run lands");
        check (st::worthMidi (fromDb (-1.0), fromDb (-1.0), clip), "Separate Stems: the strongest stem gets MIDI");
        // a real part, quiet in the mix: a bass 16 dB under the clip beside a vocal 2 dB under it
        check (st::worthMidi (fromDb (-16.0), fromDb (-2.0), clip), "Separate Stems: a quiet part you can hear (14 dB under the strongest stem) gets MIDI");
        check (! st::worthMidi (fromDb (-40.0), fromDb (-2.0), clip), "Separate Stems: a stem 40 dB under the clip gets no MIDI");
        check (! st::worthMidi (0.0, fromDb (-2.0), clip), "Separate Stems: an empty stem gets no MIDI");
    }
}
