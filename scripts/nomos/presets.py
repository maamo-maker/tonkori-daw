#!/usr/bin/env python3
"""Nomos: writes resources/presets/note.nomos.json. A tongue, scale or wave is given by name, so the lists can grow."""
import json, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); sys.path.insert(0, HERE)
from scales import SCALES
from tongues import M, H, ORDER
T = {(M.get(k) or H[k])['name']: i for i, k in enumerate(ORDER)}
S = {s[0]: i for i, s in enumerate(SCALES)}
W = re.findall(r'"([^"]+)"', open(os.path.join(ROOT, 'src/fx/NomosWaves.h')).read().split('waveNames[numWaves] = {')[1].split('};')[0]); W = {n: i for i, n in enumerate(W)}
RATE = {n: i for i, n in enumerate("1/1 1/2. 1/2 1/2T 1/4. 1/4 1/4T 1/8. 1/8 1/8T 1/16. 1/16 1/16T 1/32 1/32T".split())}
CYCLE = {n: i for i, n in enumerate(["1/4", "1/2", "3/4", "1 bar", "1.5 bars", "2 bars", "3 bars", "4 bars", "6 bars", "8 bars", "16 bars"])}
ROOT_ = {n: i for i, n in enumerate("C C# D D# E F F# G G# A A# B".split())}
FORM = {1: 0, 2: 1, 4: 2, 8: 3, 16: 4}; AGAIN = {1: 0, 2: 1, 4: 2, 8: 3, 'ever': 4}


def steps(text): t = text.replace(' ', ''); return sum(1 << i for i, c in enumerate(t) if c == 'x')


def preset(name, category, description, basis, tags, **k):
    v = {}
    for key, x in k.items():
        if key == 'wave': v['wave'] = W[x]
        elif key in ('tongue', 'tongueB'): v[key] = T[x]
        elif key == 'scale': v['scale'] = S[x]
        elif key == 'root': v['root'] = ROOT_[x]
        elif key == 'cycle': v['cycle'] = CYCLE[x]
        elif key.endswith('Rate'): v[key] = RATE[x]
        elif key in ('gate', 'tie'): v[key] = steps(x)
        elif key == 'form': v['form'] = FORM[x]
        elif key == 'again': v['again'] = AGAIN[x]
        elif key in ('f', 'm'):
            for i, y in enumerate(x): v[key + str(i + 1)] = y
        else: v[key] = x
    return dict(name=name, category=category, description=description, basis=basis, tags=tags, values=v)


WAVE = "A wave read as a melody by a playhead in time; Tonkori's original set"
TALK = "The tongues' measured and written tables (docs/NOMOS.md); Tonkori's original set"
P = [
    preset("Wave and Answer", "Starting Points", "The wave asks for a phrase, a saxophone's language answers. Turn Speak up for more of it.", TALK, ["start", "call and response"]),
    preset("The Wave Alone", "Starting Points", "No tongue: the shape is the tune. Turn Frame, then draw in the Gate.", WAVE, ["start", "sequencer"], speak=0, wave="Two Summits", cycle="1 bar", gate="x.xx .xx. x.xx .x.x", tie=".... ...x .... ....", scale="Dorian"),
    preset("Sheets of Sixteenths", "Starting Points", "Speak at 100: runs, thirds and fourths in D Dorian. Pace at Double time, so it is sixteenths at any tempo.", TALK, ["sax", "modal", "dense"], speak=100, tongue="Hamlet", scale="Dorian", root="D", low=46, high=82, wave="Climbing Arcs", cycle="4 bars", follow=40, pace=3),
    preset("Few Notes, Long Silences", "Starting Points", "A trumpet's economy: half steps, one colour, space. Breath at 130, Pace as played.", TALK, ["trumpet", "space"], speak=100, tongue="Alton", breath=130, scale="Dorian", root="F", low=53, high=77, wave="Slack Water", cycle="4 bars", pace=1),
    preset("Hold a Chord", "Starting Points", "MIDI in on Quantizer: hold a chord and only its notes are played. Let go for silence.", WAVE, ["chords", "keys"], speak=0, input=4, wave="Pendulum", cycle="1 bar", gate="xxxx xxxx xxxx xxxx", low=48, high=84),
    preset("Free of the Key", "Creative", "Folk-plain cells, each phrase free to start in a key of its own. Outside is how free.", TALK, ["free", "alto"], speak=100, tongue="Fort Worth", scale="Major", root="F", outside=60, low=56, high=84, wave="Question and Answer", cycle="2 bars"),
    preset("Dawn Raga", "Creative", "Bends, a raga and its own way up and down. Put a plucked string after it; Bend is at 100.", TALK, ["raga", "bends", "sitar"], speak=100, tongue="Varanasi", root="D", bend=100, low=50, high=80, wave="Arch", cycle="8 bars", form=8, again=1),
    preset("Raga on a Drone", "Creative", "The same language in one register over a held tonic. No bends, so the drone can stay.", TALK, ["raga", "drone"], speak=100, tongue="Maihar", root="C", bend=0, low=48, high=74, wave="Long Rise", cycle="8 bars", form=8),
    preset("Long Legato Eighths", "Guitars", "A guitarist's line: chromatic notes tucked in, few leaps, phrases of twelve beats.", TALK, ["guitar", "legato"], speak=100, tongue="Lee's Summit", scale="Lydian", root="D", low=50, high=84, wave="Ridge Line", cycle="4 bars", pace=1),
    preset("Two Hands Thinking", "Keys & Synths", "One line that is two: groups of five and seven across the bar, a low voice every third note.", TALK, ["piano", "odd groups"], speak=100, tongue="West Hartford", scale="Minor", root="A", low=41, high=84, wave="Double High Water", cycle="4 bars"),
    preset("Rootless Light", "Keys & Synths", "Lines that start after the beat, with chords under the long notes.", TALK, ["piano", "chords"], speak=100, tongue="Plainfield", scale="Major", root="Eb" if "Eb" in ROOT_ else "D#", low=48, high=84, wave="Low Hills", cycle="4 bars"),
    preset("Hammered Pentatonics", "Keys & Synths", "Fours over an open fifth, a half step out and home again.", TALK, ["piano", "modal", "dense"], speak=100, tongue="West Philly", scale="Dorian", root="D", low=41, high=89, wave="Rolling", cycle="2 bars"),
    preset("Two Players, One Pattern", "Creative", "One slips ahead by a sixteenth every four times round. Leave it for five minutes.", TALK, ["phase", "minimal"], speak=100, tongue="New York", scale="Dorian", root="E", low=60, high=79, again="ever", wave="Seven Steps", cycle="3/4", follow=60),
    preset("Growing by One", "Creative", "A figure of three notes becomes eight and shrinks again, each length twice.", TALK, ["additive", "minimal"], speak=100, tongue="Baltimore", scale="Minor", root="A", low=57, high=77, again="ever", wave="Arch", cycle="1/2", follow=60),
    preset("Bells and a Scale", "Creative", "A voice that walks and a voice that only knows three notes. Slow the session to 60.", TALK, ["bells", "still"], speak=100, tongue="Paide", scale="Minor", root="A", low=57, high=76, wave="Long Fall", cycle="4 bars"),
    preset("Twelve Notes in Turn", "Creative", "A new row for every Take, forwards, upside down, backwards, and both.", TALK, ["twelve tones", "row"], speak=100, tongue="Leopoldstadt", root="C", low=46, high=84, wave="Low Hills", cycle="4 bars"),
    preset("Row with a Waltz In It", "Creative", "Twelve tones built of triads: it nearly remembers a tune.", TALK, ["twelve tones", "row", "tender"], speak=100, tongue="Carinthia", root="G", low=50, high=84, wave="Arch", cycle="2 bars"),
    preset("Atoms and Silence", "Creative", "Three-note atoms across five octaves. Try it on a glockenspiel.", TALK, ["twelve tones", "points"], speak=100, tongue="Mittersill", root="C", low=36, high=96, wave="Archipelago", cycle="4 bars"),
    preset("Four Speeds, One Cloud", "Creative", "Four voices of one line, each at its own pace, a half step apart. Strings, long attack.", TALK, ["cloud", "texture"], speak=100, tongue="Transylvania", low=58, high=70, vel=55, wave="Glacier", cycle="8 bars", form=8),
    preset("Five Against Four", "Creative", "A canon whose second voice starts late and arrives with the first.", TALK, ["canon", "player piano"], speak=100, tongue="Texarkana", scale="Mixolydian", root="G", low=48, high=84, wave="Climbing Arcs", cycle="4 bars", form=4),
    preset("Interlocking Hands", "Creative", "Two halves of one melody at sixteenths. Bells or metal, tempo 130 and up.", TALK, ["gamelan", "bells"], speak=100, tongue="Ubud", root="C#", low=61, high=80, again=4, wave="Eight Steps", cycle="1 bar", follow=60),
    preset("One Line That Is Two", "Creative", "Roots that fall by fifths, a bass and a tune taking turns. For a cello or a harpsichord.", TALK, ["counterpoint", "baroque"], speak=100, tongue="Eisenach", root="D", low=43, high=74, wave="Falling Terraces", cycle="2 bars"),
    preset("Chord Weather", "Creative", "Chords that move with the tune in whole tones and pentatonics.", TALK, ["planing", "impressionist"], speak=100, tongue="Saint-Germain", root="Db" if "Db" in ROOT_ else "C#", low=55, high=88, wave="Swell", cycle="4 bars"),
    preset("Coins Decide", "Creative", "Silence, and now and then a sound. Two sounds in a bar is a lot.", TALK, ["chance", "silence"], speak=100, tongue="Stony Point", low=30, high=98, wave="Karst", cycle="8 bars", form=8),
    preset("Overtone Song", "Creative", "A melody of overtones over one note: made for Yenisei after it, or any clear tone.", TALK, ["overtones", "drone"], speak=100, tongue="Kyzyl", root="C", low=60, high=84, wave="Swell", cycle="4 bars", form=8),
    preset("Saxophone Meets the Row", "Creative", "Half a saxophone's language, half a serialist's, and the row's order over both.", TALK, ["blend", "twelve tones"], speak=100, tongue="Hamlet", tongueB="Mittersill", blend=45, process=2, low=44, high=86, wave="Badlands", cycle="4 bars"),
    preset("Desert and Delta", "Guitars", "A desert guitar's circling cell mixed with a trumpet's blues.", TALK, ["blend", "blues", "guitar"], speak=100, tongue="Niafunke", tongueB="Alton", blend=40, scale="Minor Pentatonic", root="A", low=45, high=72, wave="Dunes", cycle="2 bars"),
    preset("Acid Tides", "Bass", "The wave alone, tied steps for slides: put a mono synth with legato after it.", WAVE, ["bass", "slides", "sequencer"], speak=0, wave="River Bore", cycle="1 bar", gate="x.xx x.x. xx.x x.xx", tie="..x. ..x. .x.. ..x.", scale="Phrygian", root="A", low=33, high=57, len=60, f=[0, 20, 0, 45, 0, 10, 60, 30], frameSteps=8, frameRate="1/2", modTo=0, m=[100, 60, 85, 60, 100, 60, 75, 60, 100, 90, 60, 80, 100, 60, 85, 70]),
    preset("Four Clocks Drifting", "Keys & Synths", "Gate of 7, ties of 5, frames of 3, odds of 11: it does not repeat for a long while.", WAVE, ["polymeter", "sequencer", "generative"], speak=0, wave="Two Harmonics Crossing", cycle="1.5 bars", gate="x.xxx.x", gateSteps=7, tie="..x..", tieSteps=5, frameSteps=3, frameRate="1/4.", f=[0, 40, 70], modSteps=11, modTo=1, m=[100, 100, 60, 100, 80, 100, 40, 100, 100, 70, 100], scale="Major Pentatonic", root="F", low=53, high=89),
]
if __name__ == '__main__':
    for p in P: assert len(p['name']) <= 28 and len(p['description']) <= 140, (p['name'], len(p['name']), len(p['description']))
    out = os.path.join(ROOT, 'resources/presets/note.nomos.json')
    open(out, 'w').write(json.dumps(dict(plugin='note.nomos', format=1, presets=P), indent=2, ensure_ascii=False) + '\n'); print(len(P), 'presets')
