#!/usr/bin/env python3
"""Writes resources/presets/inst.charonia.json. Run it after editing the list below (docs/PRESETS.md has the rules, group 115 holds them)."""
import json, pathlib
PT, TP, HN, TB, BT, TU, CT = range(7)
LEG, LONG, PORT, MARC, FP, SWELL, FLUT, GROWL, TRILL, STAC, DOUBLE, GLISS, RIP, FALL = range(14)
STAGE, HALL, STUDIO, CHAPEL = range(4)
OPEN, STRAIGHT, HARMON, STOPPED = range(4)
def mics(a, b, c, d): return dict(close=a, tree=b, wide=c, far=d)
ORCH = "Strings & Orchestral"
P = [
 ("Trumpet on the Stage", "Starting Points", "A soloist, legato, on a scoring stage. Overlap the notes to slur them; the wheel or a breath controller shapes the line.", "start solo", dict(instrument=TP)),
 ("Horn on the Stage", "Starting Points", "A soloist, legato, round and a little behind the others, as horns sit.", "start solo", dict(instrument=HN, **mics(-9,-1,-6,-7))),
 ("Trombone on the Stage", "Starting Points", "A soloist, legato. In the window, drag the slide.", "start solo", dict(instrument=TB)),
 ("Tuba on the Stage", "Starting Points", "A soloist, legato, the floor of the brass.", "start solo", dict(instrument=TU)),
 ("Dry for Your Own Room", "Starting Points", "The instrument alone: reverb off, for a room or a send of your own.", "start dry close", dict(instrument=TP, reverb=0)),
 # one player
 ("Trumpet Over the Plain", ORCH, "Alone and far off, in no hurry.", "solo far noble", dict(instrument=TP, dyn=48, phrase=75, vib=120, room=CHAPEL, **mics(-14,-5,-4,-3))),
 ("Lullaby on a Horn", ORCH, "Soft and covered, each note leaning into the next.", "solo soft warm", dict(instrument=HN, dyn=34, edge=-35, phrase=85, slur=-25, room=HALL, **mics(-7,-2,-6,-7))),
 ("Baroque Trumpet Call", ORCH, "High, bright and clean, with trills by the lips alone.", "solo high bright baroque", dict(instrument=PT, edge=15, tongue=135, trillRate=8.2, vib=40, room=CHAPEL, **mics(-5,-3,-7,-9))),
 ("After Hours, Harmon", ORCH, "A harmon mute against the microphone: thin, near, and mostly air.", "solo jazz mute close", dict(instrument=TP, mute=HARMON, dyn=38, breath=190, vib=180, slides=45, slur=-20, room=STUDIO, **mics(1,-9,-16,-20))),
 ("Straight Mute Answer", ORCH, "Pointed and nasal, from the back of the band.", "solo mute short", dict(instrument=TP, mute=STRAIGHT, art=PORT, tongue=140, room=STUDIO, **mics(-4,-3,-10,-13))),
 ("Stopped Horn", ORCH, "The hand in the bell, and blown hard: a horn that snarls.", "solo stopped brassy", dict(instrument=HN, mute=STOPPED, art=MARC, dyn=70, **mics(-3,-2,-8,-10))),
 ("Trombone Ballad", ORCH, "Slow, with the slide in every slur.", "solo jazz warm slide", dict(instrument=TB, slides=70, slur=-45, vib=230, dyn=46, phrase=75, room=STUDIO, **mics(-1,-6,-13,-17))),
 ("Tuba by the River", ORCH, "A tune for the lowest of them, sung and not stamped.", "solo low warm", dict(instrument=TU, dyn=50, phrase=70, vib=150, edge=-10, room=HALL, **mics(-4,-2,-8,-10))),
 # ways to play
 ("Fanfare on the Beat", ORCH, "Recorded staccato, its beginnings trimmed so that it sits on the grid. Three trumpets.", "staccato short fanfare", dict(instrument=TP, art=STAC, players=3, tight=100, loose=25, width=55, room=HALL, **mics(-5,-1,-7,-10))),
 ("Horns Rip to the Top", ORCH, "Four horns tear up through the harmonics to the note. Play high.", "rip section loud", dict(instrument=HN, art=RIP, players=4, dyn=85, loose=55, width=70, **mics(-9,-1,-4,-6))),
 ("Trombones, Marcato", ORCH, "Three trombones, each note hit and held.", "marcato section loud", dict(instrument=TB, art=MARC, players=3, dyn=78, loose=35, width=60, **mics(-7,-1,-5,-8))),
 ("Baroque Lip Trills", ORCH, "A trill by the lips alone, high up where the harmonics lie a step apart.", "trill high baroque", dict(instrument=PT, art=TRILL, trillRate=7.6, dyn=52, edge=10, room=CHAPEL, **mics(-5,-3,-7,-9))),
 ("Loud and Then Soft", ORCH, "Fortepiano: struck, and at once a whisper. Two trumpets.", "fortepiano section", dict(instrument=TP, art=FP, players=2, loose=30, width=45, room=HALL)),
 ("Swell to the Downbeat", "Post & Dialogue", "From nothing to everything in a second and a half. Swell sets how long.", "swell rise trailer", dict(instrument=HN, art=SWELL, players=4, dyn=92, swell=1.5, loose=40, width=80, **mics(-9,-1,-4,-5))),
 ("Double Tongued Trumpets", ORCH, "Hold a note and the tongue repeats it. Double sets how fast.", "tongue fast", dict(instrument=TP, art=DOUBLE, players=2, tongRate=11.5, tongue=125, loose=20, width=40)),
 ("Wasps in the Brass", "Creative", "Flutter tongue behind straight mutes: a swarm.", "flutter mute section odd", dict(instrument=TP, art=FLUT, mute=STRAIGHT, players=4, loose=80, width=100, flutRate=27, **mics(-6,-2,-5,-7))),
 ("Circus Trombone", "Creative", "Glissando from note to note, as far as the slide goes and further.", "gliss slide comic", dict(instrument=TB, art=GLISS, edge=25, slur=-20, room=STUDIO, **mics(-1,-5,-12,-15))),
 ("Falling Off the End", "Creative", "Big band falls: each note drops as it is let go.", "fall jazz section", dict(instrument=TP, art=FALL, players=4, dyn=80, edge=20, loose=45, width=70, room=STUDIO, **mics(-4,-3,-9,-12))),
 # several
 ("Horns in Chords", ORCH, "A player for each note of a chord: soft, round, a little far.", "section chords warm", dict(instrument=HN, chords=1, dyn=42, loose=40, width=85, edge=-15, room=HALL, **mics(-11,-2,-4,-6))),
 ("Trombone Chorale", ORCH, "Trombones, one to each note, as they played from towers.", "section chords solemn", dict(instrument=TB, chords=1, art=LONG, dyn=44, loose=35, width=80, room=CHAPEL, **mics(-9,-3,-4,-5))),
 ("Trumpets in Chords", ORCH, "Close harmony, clear and level.", "section chords bright", dict(instrument=TP, chords=1, dyn=55, loose=30, width=75, **mics(-8,-1,-6,-8))),
 ("Four Horns As One", ORCH, "All four on one line, for the big tune.", "section loud noble", dict(instrument=HN, players=4, dyn=72, loose=45, width=65, slides=15, **mics(-10,-1,-4,-6))),
 ("Low Brass", ORCH, "Bass trombones in chords: dark, wide, and heavy when the wheel is up.", "section chords low", dict(instrument=BT, chords=1, dyn=58, loose=40, width=80, tone=-10, **mics(-9,-1,-5,-7))),
 ("Two Tubas", ORCH, "Contrabass tubas together. Long and even, under everything.", "section low", dict(instrument=CT, art=LONG, players=2, loose=40, width=40, phrase=30, **mics(-8,-1,-6,-8))),
 # for a picture
 ("Something Very Large", "Post & Dialogue", "Bass trombones, as loud as they go, the sound torn at the edge.", "low loud trailer", dict(instrument=BT, art=MARC, players=4, dyn=100, edge=70, loose=45, width=100, **mics(-5,-1,-3,-4))),
 ("Under the Mountain", "Post & Dialogue", "A contrabass tuba that growls a long way down. Good under a held shot.", "low growl suspense", dict(instrument=CT, art=GROWL, dyn=40, attack=-50, tone=-15, room=CHAPEL, **mics(-5,-4,-5,-6))),
 ("Muted Warning", "Post & Dialogue", "Three trumpets behind mutes, holding still.", "mute soft suspense", dict(instrument=TP, art=LONG, mute=STRAIGHT, players=3, dyn=28, vib=0, loose=50, width=80, room=HALL, **mics(-9,-2,-5,-6))),
 ("Brass Bass Line", "Bass", "A tuba, dry and close, tongued hard: put it under a rhythm section.", "bass dry street", dict(instrument=TU, art=PORT, reverb=0, tongue=150, edge=20, phrase=15)),
]
BASIS = "Measured from recorded players (TinySOL, Ircam, CC BY 4.0; docs/CHARONIA.md); Tonkori's original set"
out = dict(plugin="inst.charonia", format=1, presets=[dict(name=n, category=c, description=d, basis=BASIS, tags=t.split(), values=v) for n, c, d, t, v in P])
for p in out["presets"]:
    assert len(p["name"]) <= 28 and len(p["description"]) <= 140, (p["name"], len(p["description"]))
to = pathlib.Path(__file__).resolve().parents[2] / "resources/presets/inst.charonia.json"
to.write_text(json.dumps(out, indent=2, ensure_ascii=False) + "\n"); print(len(P), "presets")
