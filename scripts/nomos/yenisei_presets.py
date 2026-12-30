#!/usr/bin/env python3
"""Yenisei and Yenisei Mouth: writes resources/presets/inst.yenisei.json and fx.yenisei.json."""
import json, os, re
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
W = re.findall(r'"([^"]+)"', open(os.path.join(ROOT, 'src/fx/NomosWaves.h')).read().split('waveNames[numWaves] = {')[1].split('};')[0]); W = {n: i for i, n in enumerate(W)}
STYLE = dict(khoomei=0, sygyt=1, kargyraa=2, borbangnadyr=3, ezengileer=4); SONG = dict(wave=0, notes=1, hand=2)
STEP = {n: i for i, n in enumerate("1/1 1/2. 1/2 1/2T 1/4. 1/4 1/4T 1/8. 1/8 1/8T 1/16. 1/16 1/16T 1/32 1/32T".split())}
CYCLE = {n: i for i, n in enumerate(["1/4", "1/2", "3/4", "1 bar", "1.5 bars", "2 bars", "3 bars", "4 bars", "6 bars", "8 bars", "16 bars"])}
B = "Overtone singing as measured (Bergevin et al., eLife 2020; Bloothooft et al., JASA 1992); Tonkori's original set"


def p(name, category, description, tags, **k):
    v = {a: (STYLE[b] if a == 'style' else SONG[b] if a == 'song' else W[b] if a == 'wave' else STEP[b] if a == 'step' else CYCLE[b] if a == 'cycle' else b) for a, b in k.items()}
    return dict(name=name, category=category, description=description, basis=B, tags=tags, values=v)


SING = [
    p("Whistle over the River", "Starting Points", "Hold one low key: a clear whistle sings over it, picked out by a wave.", ["sygyt", "start"], style='sygyt', song='wave', wave="Swell", cycle="4 bars", step="1/4"),
    p("Sung from the Keys", "Starting Points", "The lowest key is the drone; a key above it asks for an overtone.", ["keys", "start"], style='sygyt', song='notes', glide=90),
    p("Soft Khoomei", "Vocals", "Drone and song evenly matched, slow to move.", ["khoomei", "soft"], style='khoomei', song='wave', wave="Low Hills", cycle="8 bars", step="1/2", glide=180, breath=25),
    p("An Octave Under", "Vocals", "Kargyraa: the false folds beat once for two. Hold a low C.", ["kargyraa", "deep"], style='kargyraa', song='wave', wave="Long Fall", cycle="4 bars", step="1/4", drone=36),
    p("Water over Stones", "Vocals", "Borbangnadyr: the song never quite settles on its overtone.", ["borbangnadyr", "trill"], style='borbangnadyr', song='wave', wave="Rolling", cycle="4 bars", step="1/2"),
    p("Stirrups", "Vocals", "Ezengileer: a trot in time with the session. Try 110 BPM.", ["ezengileer", "rhythm"], style='ezengileer', song='wave', wave="Arch", cycle="2 bars", step="1/4"),
    p("Three on the Steppe", "Vocals", "Three singers a little apart, wide, long in the breath.", ["choir", "wide"], style='khoomei', song='wave', wave="Slack Water", cycle="8 bars", step="1/2", singers=3, attack=400, release=1200, breath=20),
    p("Flute of the Throat", "Creative", "All song, hardly any drone, every harmonic from 8 to 16.", ["flute", "sharp"], style='sygyt', song='notes', ladder=4, focus=85, balance=70, glide=40, breath=30),
    p("Harmonic Arpeggio", "Creative", "Sixteenths up and down the harmonic series.", ["arpeggio", "synth"], style='sygyt', song='wave', wave="Climbing Arcs", cycle="1 bar", step="1/16", ladder=3, glide=8, attack=5),
    p("Turn It by Hand", "Creative", "Automate Overtone: whole numbers are in tune, between them is the slide.", ["hand", "automation"], style='sygyt', song='hand', overtone=9, glide=120),
]
MOUTH = [
    p("Your Sound Sings", "Starting Points", "Set Drone to your sound's own note: a wave picks its overtones one by one.", ["start"], style='sygyt', song='wave', wave="Swell", cycle="4 bars", step="1/4"),
    p("Guitar with a Throat", "Guitars", "An open low A, overtones wandering slowly. Distortion before it helps.", ["guitar", "slow"], style='khoomei', song='wave', wave="Low Hills", cycle="8 bars", step="1/2", drone=45, glide=200),
    p("Pad That Whistles", "Keys & Synths", "A wide chord in, a melody of harmonics out.", ["pad", "melody"], style='sygyt', song='wave', wave="Pendulum", cycle="4 bars", step="1/8", drone=48, focus=70),
    p("Saw Bass, Open Vowels", "Bass", "An octave under, with a mouth that opens and shuts each bar.", ["bass", "growl"], style='kargyraa', song='wave', wave="Arch", cycle="1 bar", step="1/16", drone=33, glide=60),
    p("Drum Loop on Harmonics", "Drums", "Every hit rings a harmonic of A. Steps in sixteenths.", ["drums", "resonator"], style='sygyt', song='wave', wave="Eight Steps", cycle="1 bar", step="1/16", drone=45, ladder=3, glide=6, focus=45),
    p("Played from the Keys", "Creative", "Send it MIDI: your notes choose the overtones, Drone stays put.", ["midi", "keys"], style='sygyt', song='notes', hold=1, glide=60),
    p("Galloping Noise", "Creative", "Wind or noise in, a horse going by.", ["noise", "rhythm"], style='ezengileer', song='wave', wave="Long Rise", cycle="4 bars", step="1/2", drone=41, focus=75),
    p("Wah That Counts", "Creative", "Automate Overtone from 6 to 13: a filter that clicks into tune.", ["wah", "automation"], style='khoomei', song='hand', overtone=8, glide=20, focus=70),
]
if __name__ == '__main__':
    for id_, list_ in (('inst.yenisei', SING), ('fx.yenisei', MOUTH)):
        for x in list_: assert len(x['name']) <= 28 and len(x['description']) <= 140, x['name']
        open(os.path.join(ROOT, 'resources/presets/%s.json' % id_), 'w').write(json.dumps(dict(plugin=id_, format=1, presets=list_), indent=2, ensure_ascii=False) + '\n'); print(id_, len(list_))
    f = os.path.join(ROOT, 'resources/chains/factory-chains.json'); d = json.load(open(f)); new = [
        dict(name="Overtones over the Steppe", category="Creative", description="Nomos sings a melody of overtones, Yenisei gives it a throat, a hall behind. On an empty instrument track.", basis="Tonkori's original set", inserts=[dict(plugin='note.nomos', preset="Overtone Song"), dict(plugin='inst.yenisei', preset="Sung from the Keys"), dict(plugin='fx.reverb', preset="Ambience")]),
        dict(name="Pulse for Two Players", category="Creative", description="One pattern, two players slipping apart, on struck bars.", basis="Tonkori's original set", inserts=[dict(plugin='note.nomos', preset="Two Players, One Pattern"), dict(plugin='inst.nodaline', preset=None)])]
    print(json.dumps(d['chains'][-1])[:300]); json.dump(new, open('/tmp/newchains.json', 'w'))
