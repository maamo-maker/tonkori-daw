#!/usr/bin/env python3
"""Writes resources/presets/inst.donax.json. Run it after editing the list below (docs/PRESETS.md has the rules, group 115 holds them)."""
import json, pathlib
PIC, FL, AFL, OB, COR, CL, BCL, BN, CBN = range(9)
LEG, LONG, PORT, ACC, ECHO, FLUT, GROWL, TRILL, BISB, STAC, DOUBLE, GLISS, FALL, BREATH = range(14)
STAGE, HALL, STUDIO, CHAPEL = range(4)
def mics(a, b, c, d): return dict(close=a, tree=b, wide=c, far=d)
ORCH = "Strings & Orchestral"
P = [
 # Starting points: each family as it is
 ("Flute on the Stage", "Starting Points", "A soloist, legato, on a scoring stage. Overlap the notes to slur them; the wheel or a breath controller shapes the line.", "start solo", dict(instrument=FL)),
 ("Oboe on the Stage", "Starting Points", "A soloist, legato: narrow and steady, it carries over everything.", "start solo", dict(instrument=OB)),
 ("Clarinet on the Stage", "Starting Points", "A soloist, legato, without vibrato, as it is played in an orchestra.", "start solo", dict(instrument=CL)),
 ("Bassoon on the Stage", "Starting Points", "A soloist, legato, from the low B flat to the tenor's range.", "start solo", dict(instrument=BN)),
 ("Dry for Your Own Room", "Starting Points", "The instrument alone: reverb off, for a room or a send of your own.", "start dry close", dict(instrument=CL, reverb=0)),
 # One player
 ("Flute at Noon", ORCH, "Low and lazy, the breath in the sound, the vibrato slow to come.", "solo warm breath", dict(instrument=FL, dyn=42, vib=115, vibDelay=150, breath=190, phrase=80, edge=-20, room=HALL, **mics(-3,-2,-8,-11))),
 ("Silver in the Chapel", ORCH, "A flute by itself under a stone roof. Leave room between the phrases.", "solo air", dict(instrument=FL, art=LONG, vib=85, phrase=65, room=CHAPEL, **mics(-6,-3,-6,-8))),
 ("Alto Flute, Near", ORCH, "Dark, and so close that the breath is half of it.", "solo close intimate", dict(instrument=AFL, dyn=35, breath=240, vib=80, tone=-10, room=STUDIO, **mics(0,-9,-16,-20))),
 ("Piccolo Over the Band", ORCH, "Bright and hard tongued, over everybody else.", "solo bright march", dict(instrument=PIC, art=ACC, edge=30, tongue=140, vib=60, **mics(-8,-1,-6,-9))),
 ("Oboe Lament", ORCH, "A slow line with wide vibrato, each note leaning on the next.", "solo sad warm", dict(instrument=OB, vib=160, vibDelay=70, phrase=90, slur=-25, slides=30, dyn=52, room=HALL, **mics(-5,-2,-7,-9))),
 ("Shepherd's Cor Anglais", ORCH, "Far off and unhurried, as from a hillside.", "solo far pastoral", dict(instrument=COR, vib=110, phrase=75, dyn=50, room=CHAPEL, **mics(-14,-5,-4,-3))),
 ("Clarinet from Nothing", ORCH, "Echo tone: it begins under the silence. The wheel brings it out.", "solo soft echo", dict(instrument=CL, art=ECHO, dyn=18, attack=-60, phrase=70, room=HALL, **mics(-6,-2,-6,-8))),
 ("Late Set Clarinet", ORCH, "Vibrato, slides and a little breath, for after midnight.", "solo jazz slide", dict(instrument=CL, vib=260, vibRate=108, slides=70, slur=-35, breath=170, inton=80, room=STUDIO, **mics(0,-7,-14,-18))),
 ("Street Band Clarinet", ORCH, "Quick fingers, trills, slides up to the note.", "solo folk dance", dict(instrument=CL, edge=35, tongue=150, slur=45, slides=55, vib=180, trillRate=9.5, trillInt=0, room=STUDIO, **mics(-1,-6,-12,-16))),
 ("Bassoon at the Opening", ORCH, "A bassoon at the top of its range, alone, a little strained. Play high.", "solo high exposed", dict(instrument=BN, edge=15, vib=120, vibDelay=60, dyn=48, slides=35, phrase=70, room=HALL, **mics(-3,-2,-8,-10))),
 ("Without Vibrato", ORCH, "A plain, steady sound: early music, or a drone under something else.", "solo plain early", dict(instrument=OB, vib=0, inton=20, phrase=20, room=CHAPEL, **mics(-5,-3,-8,-10))),
 ("Breath and Keys", ORCH, "A flute a hand's breadth away: more air than tone.", "solo close air", dict(instrument=FL, dyn=20, breath=400, edge=-60, vib=40, room=STUDIO, **mics(2,-14,-24,-28))),
 # Tongue and fingers
 ("Woods on the Beat", ORCH, "Recorded staccato, its beginnings trimmed so that it sits on the grid.", "staccato short tight", dict(instrument=CL, art=STAC, tight=100, room=STUDIO, **mics(-2,-3,-10,-14))),
 ("Laughing Bassoon", ORCH, "Short and dry, low in the range: a walk that is not quite serious.", "staccato comic", dict(instrument=BN, art=STAC, tight=75, human=140, room=STUDIO, **mics(-1,-5,-12,-15))),
 ("Double Tongued Flute", ORCH, "Hold a note and the tongue repeats it. Double sets how fast.", "tongue fast", dict(instrument=FL, art=DOUBLE, tongRate=11, tongue=120, **mics(-4,-1,-8,-10))),
 ("Two Oboes, Portato", ORCH, "Every note begun again in one breath, as in a slow march.", "portato pair", dict(instrument=OB, art=PORT, players=2, loose=35, width=40, room=HALL, **mics(-5,-1,-7,-10))),
 ("Trills for Birds", ORCH, "A flute's trill, fast and high, a whole step up.", "trill solo bird", dict(instrument=FL, art=TRILL, trillRate=10.5, dyn=50, room=CHAPEL, **mics(-6,-3,-5,-7))),
 ("Fluttering Flutes", ORCH, "Three flutes, the tongue fluttering: a shiver or a swarm, by the wheel.", "flutter section", dict(instrument=FL, art=FLUT, players=3, loose=70, width=85, **mics(-8,-2,-5,-8))),
 # Several
 ("Three Flutes", ORCH, "All three on one line, seated side by side.", "section three", dict(instrument=FL, players=3, loose=45, width=65, vib=80, **mics(-9,-1,-5,-8))),
 ("Clarinets in Chords", ORCH, "A player for each note of a chord: soft, closed and even.", "section chords choir", dict(instrument=CL, chords=1, dyn=40, loose=35, width=85, edge=-20, room=HALL, **mics(-9,-2,-5,-7))),
 ("Flute Choir", ORCH, "Alto flutes, one to each note, in a chapel.", "section chords soft", dict(instrument=AFL, chords=1, dyn=45, vib=70, loose=50, width=100, breath=130, room=CHAPEL, **mics(-12,-4,-4,-5))),
 ("Reeds at Dawn", ORCH, "Cors anglais in chords, hardly begun.", "section chords dark", dict(instrument=COR, chords=1, dyn=28, attack=-45, vib=50, loose=60, width=90, room=CHAPEL, **mics(-12,-4,-5,-5))),
 ("Four Bassoons", ORCH, "Four on one line, the weight under a tune.", "section low", dict(instrument=BN, players=4, loose=45, width=60, vib=60, **mics(-8,-1,-6,-9))),
 # For a picture, and for other things
 ("Something in the Cellar", "Post & Dialogue", "A contrabassoon, low and growling. It is not pleased.", "low growl suspense", dict(instrument=CBN, art=GROWL, dyn=55, edge=25, tone=-15, **mics(-2,-3,-8,-9))),
 ("Under the Floorboards", "Post & Dialogue", "A bass clarinet that only murmurs. Good under a held shot.", "low soft suspense", dict(instrument=BCL, art=LONG, dyn=15, attack=-70, breath=220, vib=0, room=CHAPEL, **mics(-4,-4,-7,-8))),
 ("Breath Alone", "Creative", "The air in the tube, without the note: wind with a pitch.", "air noise wind", dict(instrument=FL, art=BREATH, breath=320, room=CHAPEL, **mics(-2,-4,-6,-7))),
 ("Two Colours of One Note", "Creative", "Bisbigliando: the same note by two fingerings in turn.", "bisbigliando shimmer", dict(instrument=AFL, art=BISB, trillRate=6, dyn=45, room=CHAPEL, **mics(-5,-4,-5,-7))),
 ("Sirens", "Creative", "Clarinets that slide from note to note, each at a pace of its own.", "gliss slide odd", dict(instrument=CL, art=GLISS, players=4, loose=100, width=100, human=160, slur=-50, room=HALL, **mics(-6,-3,-5,-7))),
 ("Falling Away", "Creative", "Each note drops as it is let go.", "fall comic", dict(instrument=CL, art=FALL, edge=25, room=STUDIO, **mics(-2,-4,-11,-14))),
 ("A Flute Too Long", "Creative", "A tube that nobody has built: an alto flute, longer still.", "odd deep", dict(instrument=AFL, size=-90, transp=-7, breath=180, dyn=55, room=CHAPEL, **mics(-4,-4,-6,-7))),
 ("Bass Clarinet Line", "Bass", "Dry and close, tongued hard: put it under a rhythm section.", "bass dry", dict(instrument=BCL, art=PORT, reverb=0, tongue=150, edge=20, tone=8, phrase=15)),
]
BASIS = "Measured from recorded players (TinySOL, Ircam, CC BY 4.0; docs/DONAX.md); Tonkori's original set"
out = dict(plugin="inst.donax", format=1, presets=[dict(name=n, category=c, description=d, basis=BASIS, tags=t.split(), values=v) for n, c, d, t, v in P])
for p in out["presets"]:
    assert len(p["name"]) <= 28 and len(p["description"]) <= 140, (p["name"], len(p["description"]))
to = pathlib.Path(__file__).resolve().parents[2] / "resources/presets/inst.donax.json"
to.write_text(json.dumps(out, indent=2, ensure_ascii=False) + "\n"); print(len(P), "presets")
