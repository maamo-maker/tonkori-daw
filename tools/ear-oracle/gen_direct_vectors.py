"""Reference gains for Tonkori Immersive's beds (phase 3, self-test group 72): BS.2127's direct-speakers path.

For every bed layout and output layout among Tonkori's presets, EAR's DirectSpeakers panner gives the gains of each bed
channel to the output's channels. Run from the repository's root, with EAR checked out at the commit
tools/ear-oracle/README.md pins:

    python3 -I tools/ear-oracle/gen_direct_vectors.py <path to the EAR checkout>

Writes tests/immersive/direct.txt. Each line: bed preset, output preset, the bed channel's index, a colon, the gains
for every output channel (LFE included, BS.2051's order). A bed in an ITU layout carries that layout's common pack, so
EAR applies its mapping rules, as Tonkori does; 9.1.6 (Tonkori's own) has none. 9.1.6 is a bed here but not an output:
EAR cannot build its direct-speakers panner for a layout outside BS.2051.
"""
import os
import sys

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
EAR = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "..", "ebu_adm_renderer")
sys.path[:0] = [HERE, EAR]

from ear.core import bs2051  # noqa: E402
from ear.core.layout import Layout, Channel  # noqa: E402
from ear.core.geom import PolarPosition  # noqa: E402
from ear.core.direct_speakers.panner import DirectSpeakersPanner, itu_packs  # noqa: E402
from ear.core.metadata_input import DirectSpeakersTypeMetadata, ExtraData  # noqa: E402
from ear.fileio.adm.elements import (AudioBlockFormatDirectSpeakers, DirectSpeakerPolarPosition, BoundCoordinate,  # noqa: E402
                                     AudioPackFormat, TypeDefinition, Frequency)

PRESETS = [("2.0", "0+2+0"), ("5.1", "0+5+0"), ("7.1", "0+7+0"), ("5.1.4", "4+5+0"), ("7.1.4", "4+7+0"),
           ("9.1.4", "4+9+0"), ("22.2", "9+10+3"), ("9.1.6", None)]


def layout_for(name, system):
    if system is not None:
        return bs2051.get_layout(system)
    # 9.1.6: 7.1.4's speakers, then the wides and the side heights (src/immersive/Layouts.h)
    base = bs2051.get_layout("4+7+0")
    extra = [("M+060", 60, 0), ("M-060", -60, 0), ("U+090", 90, 30), ("U-090", -90, 30)]
    chans = list(base.channels) + [Channel(name=n, polar_position=PolarPosition(az, el, 1.0)) for n, az, el in extra]
    return Layout(name="9.1.6", channels=chans)


def pack_id(system):
    for k, v in itu_packs.items():
        if v == system and k != "AP_0001000c":
            return k
    return None


def fmt(v):
    return format(float(v), ".17g")


def main():
    lines = []
    for out_name, out_sys in PRESETS:
        if out_sys is None:
            continue        # EAR's direct-speakers panner needs allocentric positions, which BS.2127 has for BS.2051's layouts only
        out_layout = layout_for(out_name, out_sys)
        panner = DirectSpeakersPanner(out_layout)
        for bed_name, bed_sys in PRESETS:
            bed_layout = layout_for(bed_name, bed_sys)
            pid = pack_id(bed_sys) if bed_sys is not None else None
            packs = [AudioPackFormat(id=pid, audioPackFormatName=bed_sys, type=TypeDefinition.DirectSpeakers,
                                     is_common_definition=True)] if pid is not None else None
            for i, ch in enumerate(bed_layout.channels):
                pos = DirectSpeakerPolarPosition(bounded_azimuth=BoundCoordinate(float(ch.polar_position.azimuth)),
                                                 bounded_elevation=BoundCoordinate(float(ch.polar_position.elevation)),
                                                 bounded_distance=BoundCoordinate(1.0))
                bf = AudioBlockFormatDirectSpeakers(position=pos, speakerLabel=[ch.name])
                extra = ExtraData(channel_frequency=Frequency(lowPass=120.0) if ch.is_lfe else Frequency())
                tm = DirectSpeakersTypeMetadata(block_format=bf, audioPackFormats=packs, extra_data=extra)
                g = panner.handle(tm)
                lines.append("%s %s %d : %s" % (bed_name, out_name, i, " ".join(fmt(x) for x in g)))
    out = os.path.join(HERE, "..", "..", "tests", "immersive", "direct.txt")
    with open(out, "w") as f:
        f.write("# EAR %s, DirectSpeakers: bed preset, output preset, bed channel : gains (tools/ear-oracle/gen_direct_vectors.py)\n" % "5bb17b42")
        f.write("\n".join(lines) + "\n")
    print("wrote", len(lines), "lines to", os.path.normpath(out))


main()
