#!/usr/bin/env python3
"""Writes resources/presets/inst.chelys.json. Run it after editing the list below (docs/PRESETS.md has the rules, group 115 holds them)."""
import json, pathlib
VN, VA, VC, CB = 0, 1, 2, 3
LEG, LONG, MARC, FLAUT, PONT, TREM, TRILL, HARM, STAC, SPIC, PIZZ, SNAP, LEGNO, SLIDE, TAPS = range(15)
STAGE, HALL, STUDIO, CHAPEL = range(4)
def mics(a, b, c, d): return dict(close=a, tree=b, wide=c, far=d)
P = [
 # Starting points: each of the four, as it is
 ("Cello on the Stage", "Starting Points", "A soloist, legato. Play softly for slides, hard for a new bow; move Dynamics or the wheel to shape the line.", "start solo", dict(instrument=VC)),
 ("Violin on the Stage", "Starting Points", "A soloist, legato, on a scoring stage. Overlap the notes to slur them.", "start solo", dict(instrument=VN)),
 ("Viola on the Stage", "Starting Points", "A soloist, legato: between the two, darker than a violin and nearer than a cello.", "start solo", dict(instrument=VA)),
 ("Contrabass on the Stage", "Starting Points", "A soloist with the bow, low and slow to speak. Shorter bows than the other three.", "start solo", dict(instrument=CB)),
 ("Dry for Your Own Room", "Starting Points", "The instrument alone: reverb off, for a room or a send of your own.", "start dry close", dict(instrument=VC, reverb=0)),
 # One player
 ("Singing Violin", "Strings & Orchestral", "A wide, early vibrato and long phrases. Slides answer a soft touch.", "solo warm", dict(instrument=VN, vib=145, phrase=80, slides=75, slur=-20, vibDelay=75, **mics(-5,-1,-7,-9))),
 ("Cello Cantabile", "Strings & Orchestral", "As a slow movement is sung: wide vibrato, slides between the far notes.", "solo warm romantic", dict(instrument=VC, vib=138, phrase=80, slides=70, slur=-20, vibDelay=67, **mics(-5,-1,-7,-9))),
 ("Viola at Dusk", "Strings & Orchestral", "Dark and close, the bow towards the board, the open strings answering.", "solo dark soft", dict(instrument=VA, tone=-35, pos=-35, dyn=42, symp=75, vib=85, room=HALL, **mics(-2,-3,-10,-13))),
 ("Suite in a Small Hall", "Strings & Orchestral", "For unaccompanied Bach: little vibrato, open strings let ring, a bow that bites.", "solo baroque bach", dict(instrument=VC, vib=52, vibDelay=165, slides=0, open=0, bite=120, phrase=35, tone=-7, room=HALL, **mics(-3,-2,-9,-12))),
 ("Partita in the Chapel", "Strings & Orchestral", "A violin by itself under a stone roof. Chords are rolled from the lowest note.", "solo baroque bach", dict(instrument=VN, art=LONG, vib=40, open=0, chord=130, phrase=40, room=CHAPEL, **mics(-4,-3,-9,-12))),
 ("Without Vibrato", "Strings & Orchestral", "A still left hand and a steady pitch: early music, or a drone under something else.", "solo plain early", dict(instrument=VN, vib=0, inton=25, phrase=25, room=HALL)),
 ("Muted at Night", "Strings & Orchestral", "A mute on the bridge and a soft bow, far off in a chapel.", "solo mute soft", dict(instrument=VC, mute=1, vib=86, dyn=42, symp=70, phrase=70, room=CHAPEL, **mics(-8,-3,-6,-8))),
 ("Near and Breathy", "Strings & Orchestral", "So close that the hair on the string is heard. Noise sets how much of it.", "solo close intimate", dict(instrument=VC, noise=170, pos=-45, dyn=30, vib=72, tone=15, room=STUDIO, **mics(0,-10,-18,-20))),
 ("Folk Fiddle", "Strings & Orchestral", "Quick bows, open strings, next to no vibrato, in a wooden room.", "solo folk fiddle", dict(instrument=VN, vib=22, open=0, bite=160, attack=45, bowing=2, slides=35, trillRate=8.2, phrase=20, tone=12, room=STUDIO, **mics(-1,-6,-14,-18))),
 ("Tension at the Bridge", "Post & Dialogue", "Glassy and restless, almost on the bridge. Good under a held shot.", "ponticello suspense", dict(instrument=VC, art=PONT, press=35, noise=130, vib=19, symp=70, **mics(-2,-4,-10,-12))),
 ("High Glass Harmonics", "Post & Dialogue", "Whistling harmonics in a stone chapel: play high and hold.", "harmonics air high", dict(instrument=VN, art=HARM, dyn=45, noise=140, room=CHAPEL, **mics(-10,-3,-4,-5))),
 ("The Wolf on F Sharp", "Creative", "A cello with a wolf: the note the body fights with, left in. Hold the F sharp.", "wolf odd", dict(instrument=VC, wolf=100, string=3, vib=30, dyn=75, **mics(-1,-4,-12,-16))),
 # Bows and fingers
 ("Trembling Cellos", "Strings & Orchestral", "Six cellos in tremolo. Dynamics takes them from a shiver to a storm.", "tremolo section", dict(instrument=VC, art=TREM, players=6, loose=70, width=80, trem=13.5, dyn=55, **mics(-9,-2,-5,-9))),
 ("Trills in Half Steps", "Strings & Orchestral", "A trill to the half step above, gathering speed.", "trill solo", dict(instrument=VN, art=TRILL, trillInt=0, trillRate=7.4, vib=50)),
 ("Bounced Bow", "Strings & Orchestral", "Spiccato: short, light and even. Touch sets how hard it lands.", "spiccato short", dict(instrument=VA, art=SPIC, players=4, loose=35, width=70, room=HALL, **mics(-5,-2,-8,-12))),
 ("Short Strokes on the Beat", "Strings & Orchestral", "Recorded staccato, its beginnings trimmed so that it sits on the grid.", "staccato short tight", dict(instrument=VC, art=STAC, tight=100, room=STUDIO, **mics(-2,-3,-10,-14))),
 ("Hammered Basses", "Strings & Orchestral", "Four contrabasses marcato, the bow biting into the string.", "marcato section low", dict(instrument=CB, art=MARC, players=4, bite=170, loose=40, width=45, **mics(-6,-1,-8,-11))),
 ("Plucked and Close", "Strings & Orchestral", "Pizzicato a metre away, the open strings ringing with it.", "pizzicato plucked", dict(instrument=VC, art=PIZZ, symp=85, tone=10, room=STUDIO, **mics(0,-6,-14,-18))),
 ("Snapped on the Board", "Strings & Orchestral", "The string pulled until it slaps the fingerboard.", "bartok pizzicato snap", dict(instrument=CB, art=SNAP, room=STUDIO, **mics(0,-5,-12,-16))),
 ("With the Wood", "Creative", "Col legno: the stick and not the hair, tapped on the string.", "legno tap", dict(instrument=VC, art=LEGNO, symp=100, human=150, room=HALL)),
 ("Knocks on the Body", "Creative", "Fingers and knuckles on the wood: each key a different place.", "percussion tap", dict(instrument=VC, art=TAPS, symp=100, room=STUDIO, **mics(0,-6,-12,-15))),
 ("Gulls on the Strings", "Creative", "Harmonic slides down the string, the gulls of a score for strings.", "slide gliss effect", dict(instrument=VC, art=SLIDE, room=CHAPEL, **mics(-6,-3,-5,-7))),
 ("Walking Bass Pizzicato", "Bass", "A contrabass plucked, dry and close: put it under a rhythm section.", "jazz pizzicato bass", dict(instrument=CB, art=PIZZ, reverb=0, tone=12, human=130)),
 # Sections
 ("First Violins", "Strings & Orchestral", "Ten violins, seated as a section. The tree hears them best.", "section ten", dict(instrument=VN, players=10, loose=60, width=90, slides=25, tone=-10, **mics(-12,-2,-4,-8))),
 ("Viola Section", "Strings & Orchestral", "Eight violas: the inner voices, warm and a little behind.", "section eight", dict(instrument=VA, players=8, loose=65, width=80, slides=25, tone=-8, **mics(-12,-2,-5,-8))),
 ("Cello Section", "Strings & Orchestral", "Eight cellos, as they sound from the conductor's place.", "section eight", dict(instrument=VC, players=8, loose=60, width=90, tone=-10, slides=25, **mics(-12,-2,-4,-8))),
 ("Contrabass Section", "Strings & Orchestral", "Five basses, the floor under everything else. Long and even.", "section low", dict(instrument=CB, art=LONG, players=5, loose=55, width=60, slides=15, phrase=30, **mics(-10,-1,-6,-9))),
 ("Flautando Choir", "Strings & Orchestral", "Six cellos with hardly any weight on the bow, in a chapel.", "section soft air", dict(instrument=VC, art=FLAUT, players=6, loose=80, width=100, pos=-80, dyn=35, noise=125, phrase=70, room=CHAPEL, **mics(-16,-4,-4,-6))),
 ("Three in the Studio", "Strings & Orchestral", "Three violins around one microphone: a pop session, tight and dry.", "session pop small", dict(instrument=VN, players=3, loose=35, width=45, vib=85, room=STUDIO, **mics(-1,-4,-12,-18))),
 ("Hushed Section", "Strings & Orchestral", "Ten violins with mutes, barely there. The wheel opens them.", "section mute soft", dict(instrument=VN, players=10, mute=1, dyn=22, loose=75, width=95, noise=120, room=HALL, **mics(-14,-3,-3,-6))),
]
BASIS = "Measured from recorded players (TinySOL, Ircam, CC BY 4.0; docs/CHELYS.md); Tonkori's original set"
out = dict(plugin="inst.chelys", format=1, presets=[dict(name=n, category=c, description=d, basis=BASIS, tags=t.split(), values=v) for n, c, d, t, v in P])
for p in out["presets"]:
    assert len(p["name"]) <= 28 and len(p["description"]) <= 140, p["name"]
to = pathlib.Path(__file__).resolve().parents[2] / "resources/presets/inst.chelys.json"
to.write_text(json.dumps(out, indent=2, ensure_ascii=False) + "\n"); print(len(P), "presets")
