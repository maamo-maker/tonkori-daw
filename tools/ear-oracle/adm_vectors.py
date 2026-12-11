"""EAR as the oracle for Tonkori Immersive's ADM in BW64 (phase 7, self-test group 76).

Writes into tests/immersive/adm/:

- ear-<name>.wav and ear-<name>.json: EAR's own BW64 container test files and EAR's ADM test file, copied from
  the EAR checkout, with what EAR reads in each (form, channels, rate, bits, frames, per-channel sums and first
  samples; the ADM's items and blocks).
- ear-written.wav and ear-written.json: an ADM BW64 file EAR's own builder and writer make (a 5.1 bed by the
  BS.2094 common definitions, polar and Cartesian objects with jumps, extent, divergence, zone exclusion,
  channel lock, screen reference and gain), and EAR's reading of it.
- ear-reads-tonkori.json: EAR's reading of the file the self-test writes ("phase7 scene.wav" in the self-test's
  folder), given as the first argument.

Run as the README in this folder says: python3 -I tools/ear-oracle/adm_vectors.py "<self-test folder>/adm/phase7 scene.wav"
with the EAR checkout beside the repository (or EAR_PATH set). It also renders the Tonkori file with EAR to 4+7+0
and prints each speaker's RMS, to show EAR renders it.
"""
import json, os, shutil, sys
from fractions import Fraction

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
EAR = os.environ.get("EAR_PATH", os.path.join(os.path.dirname(REPO), "ebu_adm_renderer"))
sys.path[:0] = [HERE, EAR]

import numpy as np
from ear.fileio import openBw64, openBw64Adm
from ear.fileio.adm.builder import ADMBuilder
from ear.fileio.adm.elements import (AudioBlockFormatObjects, ObjectPolarPosition, ObjectCartesianPosition, JumpPosition,
                                     ObjectDivergence, ChannelLock, CartesianZone, PolarZone)
from ear.fileio.adm.generate_ids import generate_ids
from ear.fileio.adm.xml import adm_to_xml
from ear.fileio.adm.chna import populate_chna_chunk
from ear.fileio.bw64.chunks import ChnaChunk, FormatInfoChunk
import lxml.etree

OUT = os.path.join(REPO, "tests", "immersive", "adm")


def f(x):
    return None if x is None else float(Fraction(x)) if isinstance(x, Fraction) else float(x)


def container(path):
    with openBw64(path) as r:
        frames = len(r) if hasattr(r, "__len__") else r._chunks[b"data"].size // r.formatInfo.blockAlignment
        samples = r.read(frames)
        return {
            "form": r.fileFormat.decode(),
            "channels": int(r.channels), "rate": int(r.sampleRate), "bits": int(r.bitdepth), "frames": int(frames),
            "sums": [float(np.sum(samples[:, c].astype(np.float64))) for c in range(r.channels)],
            "first": [[float(v) for v in samples[:8, c]] for c in range(r.channels)],
        }


def object_block(b):
    p = b.position
    d = {"rtime": f(b.rtime) if b.rtime is not None else 0.0, "duration": f(b.duration), "cartesian": bool(b.cartesian)}
    if isinstance(p, ObjectCartesianPosition):
        d.update(x=float(p.X), y=float(p.Y), z=float(p.Z))
    else:
        d.update(azimuth=float(p.azimuth), elevation=float(p.elevation), distance=float(p.distance))
    d.update(gain=float(b.gain), width=float(b.width), height=float(b.height), depth=float(b.depth))
    dv = b.objectDivergence
    d["divergence"] = float(dv.value) if dv is not None else 0.0
    d["divergenceRange"] = None if dv is None else f(dv.azimuthRange if dv.azimuthRange is not None else dv.positionRange)
    d["channelLock"] = b.channelLock is not None
    d["maxDistance"] = None if b.channelLock is None else f(b.channelLock.maxDistance)
    d["screenRef"] = bool(b.screenRef)
    d["jump"] = bool(b.jumpPosition.flag)
    d["interpolationLength"] = f(b.jumpPosition.interpolationLength) if b.jumpPosition.flag else None
    zones = []
    for z in b.zoneExclusion:
        if isinstance(z, CartesianZone):
            zones.append(dict(cartesian=True, minX=z.minX, maxX=z.maxX, minY=z.minY, maxY=z.maxY, minZ=z.minZ, maxZ=z.maxZ))
        else:
            zones.append(dict(cartesian=False, minX=z.minAzimuth, maxX=z.maxAzimuth, minY=z.minElevation, maxY=z.maxElevation, minZ=0.0, maxZ=0.0))
    d["zones"] = zones
    return d


def speaker_block(b):
    p = b.position
    return {"label": b.speakerLabel[0] if b.speakerLabel else "", "azimuth": float(p.azimuth), "elevation": float(p.elevation),
            "distance": float(p.distance)}


def adm_reading(path):
    out = container(path)
    with openBw64Adm(path) as r:
        adm = r.adm
        items = []
        for o in adm.audioObjects:
            for pack in o.audioPackFormats:
                # each of the pack's channels, and the track it is on
                track_of = {}
                for u in o.audioTrackUIDs:
                    cf = u.audioChannelFormat if getattr(u, "audioChannelFormat", None) is not None else \
                        u.audioTrackFormat.audioStreamFormat.audioChannelFormat
                    track_of[cf.id] = u.trackIndex - 1
                chans = pack.audioChannelFormats
                item = {"object": o.audioObjectName, "type": pack.type.name, "common": bool(pack.is_common_definition),
                        "tracks": [track_of.get(c.id) for c in chans], "channels": []}
                for c in chans:
                    if pack.type.name == "Objects":
                        blocks = [object_block(b) for b in c.audioBlockFormats]
                    elif pack.type.name == "DirectSpeakers":
                        blocks = [speaker_block(b) for b in c.audioBlockFormats]
                    else:
                        blocks = []
                    item["channels"].append({"name": c.audioChannelFormatName, "blocks": blocks})
                items.append(item)
        out["items"] = items
    return out


def write_json(name, data):
    with open(os.path.join(OUT, name + ".json"), "w") as fh:
        json.dump(data, fh, indent=1, sort_keys=True)
    print("wrote", name + ".json")


def ear_written(path):
    """An ADM BW64 file made by EAR's own builder and writer."""
    rate, frames = 48000, 4800
    builder = ADMBuilder()
    builder.load_common_definitions()
    builder.create_programme(audioProgrammeName="EAR Written")
    builder.create_content(audioContentName="content")
    adm = builder.adm
    ids = ["00010001", "00010002", "00010003", "00010004", "00010005", "00010006"]
    fmt = ADMBuilder.Format(channel_formats=[adm["AC_" + i] for i in ids], track_formats=[adm["AT_" + i + "_01"] for i in ids],
                            pack_format=adm["AP_00010003"], stream_formats=[adm["AS_" + i] for i in ids])
    builder.create_item_multichannel_from_format(fmt, track_indices=list(range(6)), name="Bed 5.1")
    tenth = Fraction(1, 20)
    polar = [AudioBlockFormatObjects(rtime=Fraction(0), duration=tenth, position=ObjectPolarPosition(30.0, 0.0, 1.0),
                                     width=20.0, height=5.0, gain=0.7),
             AudioBlockFormatObjects(rtime=tenth, duration=tenth, position=ObjectPolarPosition(-60.0, 15.0, 0.8),
                                     jumpPosition=JumpPosition(flag=True, interpolationLength=Fraction(1, 100)),
                                     objectDivergence=ObjectDivergence(value=0.4, azimuthRange=30.0),
                                     zoneExclusion=[PolarZone(minElevation=-10.0, maxElevation=10.0, minAzimuth=100.0, maxAzimuth=180.0)])]
    builder.create_item_objects(6, "Polar Mover", block_formats=polar)
    cart = [AudioBlockFormatObjects(rtime=Fraction(0), duration=tenth, cartesian=True, position=ObjectCartesianPosition(-0.5, 0.5, 0.0),
                                    channelLock=ChannelLock(maxDistance=0.3), screenRef=True),
            AudioBlockFormatObjects(rtime=tenth, duration=tenth, cartesian=True, position=ObjectCartesianPosition(0.25, -0.75, 0.5),
                                    width=0.2, depth=0.1, objectDivergence=ObjectDivergence(value=0.2, positionRange=0.4),
                                    zoneExclusion=[CartesianZone(minX=-1.0, maxX=-0.8, minY=-1.0, maxY=1.0, minZ=-1.0, maxZ=1.0)])]
    builder.create_item_objects(7, "Cartesian Mover", block_formats=cart)
    generate_ids(adm)
    xml = lxml.etree.tostring(adm_to_xml(adm), pretty_print=True)
    chna = ChnaChunk()
    populate_chna_chunk(chna, adm)
    rng = np.random.default_rng(76)
    samples = (rng.integers(-2500000, 2500000, size=(frames, 8)) / 8388608.0).astype(np.float64)
    with openBw64(path, "w", formatInfo=FormatInfoChunk(formatTag=1, channelCount=8, sampleRate=rate, bitsPerSample=24),
                  chna=chna, axml=xml) as w:
        w.write(samples)


def main():
    os.makedirs(OUT, exist_ok=True)
    tests = os.path.join(EAR, "ear", "fileio", "bw64", "test", "test_wav_files")
    for name in ["rect_24bit", "rect_24bit_rf64", "rect_24bit_nods64", "rect_16bit", "rect_32bit"]:
        dst = os.path.join(OUT, "ear-" + name + ".wav")
        shutil.copyfile(os.path.join(tests, name + ".wav"), dst)
        try:
            write_json("ear-" + name, container(dst))
        except Exception as e:                      # EAR refuses it: Tonkori must too
            write_json("ear-" + name, {"refused": str(e)})
    dst = os.path.join(OUT, "ear-test_bwf.wav")
    shutil.copyfile(os.path.join(EAR, "ear", "test", "data", "test_bwf.wav"), dst)
    write_json("ear-test_bwf", adm_reading(dst))
    written = os.path.join(OUT, "ear-written.wav")
    ear_written(written)
    write_json("ear-written", adm_reading(written))
    # EAR's BS.2127 renders (Tonkori's scene and EAR's test file to 4+7+0, EAR's written file to 4+5+0) at -12 dB output gain (so the test noise never clips; EAR writes at the
    # input's 24 bits): the reference Tonkori's own render (phase 2's renderer), at the same gain, is held to within
    # -80 dB RMS once it exists
    from ear.cmdline.render_file import OfflineRenderDriver

    def render(src, name, layout="4+7+0"):
        dst = os.path.join(OUT, name)
        OfflineRenderDriver(target_layout=layout, speakers_file=None, output_gain_db=-12.0, fail_on_overload=True,
                            enable_block_duration_fix=False).run(src, dst)
        with openBw64(dst) as r:
            out = r.read(len(r))
            print("EAR rendered", os.path.basename(src), "to", layout + ":", out.shape[1], "speakers,", out.shape[0], "frames; RMS",
                  ", ".join("%.4f" % np.sqrt(np.mean(out[:, c] ** 2)) for c in range(out.shape[1])))

    render(os.path.join(OUT, "ear-test_bwf.wav"), "ear-render-test_bwf-4+7+0.wav")
    render(written, "ear-render-written-4+5+0.wav", "4+5+0")      # its 5.1 bed's speakers are all in 4+5+0
    if len(sys.argv) > 1:
        tonkori = sys.argv[1]
        write_json("ear-reads-tonkori", adm_reading(tonkori))
        render(tonkori, "ear-render-tonkori-4+7+0.wav")


if __name__ == "__main__":
    main()
