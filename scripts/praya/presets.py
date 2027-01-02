#!/usr/bin/env python3
"""Writes resources/presets/inst.praya.json. Run it after editing the list below (docs/PRESETS.md has the rules, group 115 holds them)."""
import json, pathlib
LEG, LONG, MARC, HUSH, TREM, TRILL, STAC, PIZZ, FP, SWELL = range(10)
ALL, DIVIDED = 0, 1
CHAMBER, STUDIO, SYMPHONY = range(3)
STAGE, HALL, SCORING, CHAPEL = range(4)
V1, V2, VA, VC, CB, FL, OB, CL, FG, TP, HN, TB, TU = range(1, 14)
STRINGS, WOODS, BRASS = (V1, V2, VA, VC, CB), (FL, OB, CL, FG), (TP, HN, TB, TU)
DOWN, PITCH, UP = range(3)
def mics(a, b, c, d): return dict(close=a, tree=b, wide=c, far=d)
def only(*who): return {f"s{i}.on": 0 for i in range(1, 14) if i not in who}
def put(**kw): return {k.replace("_", "."): v for k, v in kw.items()}
ORCH = "Strings & Orchestral"
P = [
 ("Everyone", "Starting Points", "All thirteen sections. Play a chord and it is dealt out among them; the wheel opens it from a whisper to the full brass.", "start full legato", dict()),
 ("Strings Only", "Starting Points", "First and second violins, violas, cellos, and basses an octave under.", "start strings legato", dict(**only(*STRINGS))),
 ("Woodwinds Only", "Starting Points", "Flutes, oboes, clarinets and bassoons, a chord dealt out from the top down.", "start woodwinds legato", dict(**only(*WOODS), **mics(-9,-1,-6,-9))),
 ("Brass Only", "Starting Points", "Trumpets, horns, trombones, and a tuba an octave under.", "start brass legato", dict(**only(*BRASS))),
 ("Dry for Your Own Room", "Starting Points", "Everyone in their seats and no reverb, for a hall of your own.", "start full dry", dict(reverb=0)),
 # strings
 ("Strings, Barely There", ORCH, "Bows off the string, hardly any vibrato, a chapel a long way round it.", "strings soft still", dict(art=HUSH, dyn=22, vib=25, loose=65, phrase=60, room=CHAPEL, **only(*STRINGS), **mics(-16,-3,-4,-3))),
 ("Strings in Tremolo", ORCH, "The bow trembles and the chord holds still. Push the wheel for the storm.", "strings tremolo tension", dict(art=TREM, dyn=45, loose=70, **only(*STRINGS))),
 ("Plucked Strings", ORCH, "Pizzicato from top to bottom, loose enough to sound like many hands.", "strings pizzicato short", dict(art=PIZZ, loose=35, tight=90, room=HALL, **only(*STRINGS), **mics(-7,-1,-7,-10))),
 ("Strings Off the Bow", ORCH, "Short and bouncing, on the grid: for figures that run under everything else.", "strings staccato short fast", dict(art=STAC, loose=25, tight=100, dyn=58, **only(*STRINGS), **mics(-6,-1,-7,-11))),
 ("Serenade for Few", ORCH, "Nine string players close by. Two to a part, and you hear it.", "strings chamber warm near", dict(size=CHAMBER, dyn=48, vib=115, phrase=70, width=65, room=HALL, **only(*STRINGS), **mics(-3,-2,-10,-14))),
 ("Low Strings", ORCH, "Violas, cellos and basses: a dark floor for a slow tune.", "strings low dark", dict(dyn=46, tone=-20, size=SYMPHONY, phrase=65, **only(VA, VC, CB), **mics(-9,-1,-4,-7))),
 ("Octaves for the Big Tune", ORCH, "Every violin, viola and cello on the one line, in three octaves. Play it in the middle.", "strings unison melody romantic", dict(deal=ALL, size=SYMPHONY, dyn=72, vib=135, phrase=75, loose=60, **only(V1, V2, VA, VC), **put(s1_oct=UP, s4_oct=DOWN))),
 # winds
 ("Wind Chorale", ORCH, "The woodwinds and the horns in chords, breathing together.", "woodwinds horns chords calm", dict(art=LONG, dyn=42, phrase=60, loose=45, room=HALL, **only(FL, OB, CL, FG, HN), **mics(-9,-1,-5,-7))),
 ("Woodwind Chatter", ORCH, "Tongued short and dry. Good in quick thirds.", "woodwinds staccato short light", dict(art=STAC, size=CHAMBER, dyn=52, tight=95, loose=25, room=HALL, **only(*WOODS), **mics(-4,-2,-9,-13))),
 ("Birds Before Dawn", "Creative", "Woodwinds trilling over violins that barely touch. Play high, and not much.", "trill woodwinds violins nature", dict(art=TRILL, dyn=30, loose=90, human=170, width=100, room=CHAPEL, **only(V1, V2, FL, OB, CL), **put(s1_oct=UP, s6_oct=UP, s1_lvl=-5, s2_lvl=-5), **mics(-14,-4,-3,-4))),
 # brass
 ("Brass at Full Height", ORCH, "Trumpets, four horns, trombones and tuba, each note hit and held.", "brass marcato loud", dict(art=MARC, size=SYMPHONY, dyn=82, loose=35, **only(*BRASS), **mics(-9,-1,-4,-6))),
 ("Brass From the Tower", ORCH, "Soft brass in four parts, out of doors by the sound of it.", "brass soft chorale solemn", dict(art=LONG, dyn=36, size=STUDIO, phrase=45, room=CHAPEL, **only(*BRASS), **mics(-12,-3,-4,-4))),
 # everyone
 ("The Whole Orchestra, Loud", ORCH, "A symphony orchestra, everybody, everything. Few notes go a long way.", "full loud marcato symphony", dict(art=MARC, size=SYMPHONY, dyn=90, loose=45, **mics(-11,-1,-3,-6))),
 ("Struck and Gone", ORCH, "Fortepiano: the whole orchestra hits and is at once a whisper.", "full fortepiano drama", dict(art=FP, size=SYMPHONY, dyn=80, loose=35)),
 ("Short Chords, Everyone", ORCH, "Full stops. Bow strokes and tongues at one moment.", "full staccato short loud", dict(art=STAC, size=SYMPHONY, dyn=80, loose=25, tight=100, **mics(-8,-1,-5,-7))),
 ("Classical, Small", ORCH, "Strings, oboes, bassoons and horns, as few as in a court orchestra, with little vibrato.", "classical chamber light", dict(size=CHAMBER, vib=40, dyn=52, width=70, room=HALL, loose=35, **only(V1, V2, VA, VC, CB, OB, FG, HN), **mics(-6,-1,-7,-10))),
 ("Strings and Two Horns", ORCH, "Warm and wide: the chord in the strings, the horns inside it.", "strings horns warm", dict(dyn=50, tone=-10, phrase=65, **only(*STRINGS, HN), **put(s11_lvl=-3))),
 ("Everyone on One Line", ORCH, "No chords dealt out: each section that can reach a key plays it. Write in one or two voices.", "full unison melody", dict(deal=ALL, size=SYMPHONY, dyn=66, loose=55)),
 # for a picture
 ("Something Is Coming", "Post & Dialogue", "From nothing to everything in four seconds, and the cut is yours. Swell sets how long.", "swell rise trailer", dict(art=SWELL, swell=4.0, size=SYMPHONY, dyn=95, loose=60, **mics(-11,-1,-3,-5))),
 ("Dread, Held", "Post & Dialogue", "Low strings in tremolo over soft trombones and tuba. Hold two notes close together.", "low tremolo suspense dark", dict(art=TREM, dyn=30, tone=-25, size=SYMPHONY, loose=75, **only(VC, CB, FG, TB, TU), **mics(-10,-2,-3,-4))),
 ("The Long Shot", "Post & Dialogue", "High violins and low basses with nobody between them: a wide empty picture.", "strings wide open still", dict(art=HUSH, deal=DIVIDED, dyn=32, vib=45, phrase=40, width=100, room=CHAPEL, **only(V1, V2, CB), **put(s1_oct=UP), **mics(-15,-3,-2,-3))),
 ("Under the Dialogue", "Post & Dialogue", "Soft, slow to start, nothing bright: it stays out of a voice's way.", "soft bed warm slow", dict(art=LONG, dyn=26, tone=-35, attack=-60, phrase=30, room=HALL, **only(V2, VA, VC, CB, CL, HN), **put(s11_lvl=-4, s8_lvl=-3))),
 ("Good News From the Front", "Post & Dialogue", "Trumpets and horns over running strings, bright and in step.", "bright heroic marcato", dict(art=MARC, dyn=70, tone=15, loose=30, size=SYMPHONY, **only(V1, V2, VC, CB, TP, HN, TB))),
 # odd
 ("Seasick", "Creative", "Everyone unsure of the note and of each other.", "odd detuned loose", dict(vib=200, loose=100, human=200, width=100, dyn=45, phrase=90)),
 ("Upside Down", "Creative", "Flutes and violins an octave under, bassoons and cellos an octave over, and it nearly works.", "odd inverted colour", dict(dyn=44, **only(V1, VC, FL, FG), **put(s1_oct=DOWN, s6_oct=DOWN, s4_oct=UP, s9_oct=UP))),
 ("Basement Orchestra", "Bass", "Basses, bassoons, trombones and tuba on one low line, plucked and tongued.", "low short bass line", dict(art=PIZZ, deal=ALL, dyn=70, reverb=0, loose=15, tight=100, **only(VC, CB, FG, TB, TU))),
]
BASIS = "Measured from recorded players (docs/PRAYA.md says which, and under what licence); Tonkori's original set"
out = dict(plugin="inst.praya", format=1, presets=[dict(name=n, category=c, description=d, basis=BASIS, tags=t.split(), values=v) for n, c, d, t, v in P])
for p in out["presets"]:
    assert len(p["name"]) <= 28 and len(p["description"]) <= 140, (p["name"], len(p["name"]), len(p["description"]))
to = pathlib.Path(__file__).resolve().parents[2] / "resources/presets/inst.praya.json"
to.write_text(json.dumps(out, indent=2, ensure_ascii=False) + "\n"); print(len(P), "presets")
