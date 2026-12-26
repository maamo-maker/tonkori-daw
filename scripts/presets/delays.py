#!/usr/bin/env python3
"""Tonkori delay presets: one source for fx.delay, fx.echo and fx.flanger's preset files and their intents.

    python3 scripts/presets/delays.py            (from the repository's root)

Writes resources/presets/<id>.json in the format of docs/PRESETS.md and tests/presets/delay-intents.json, which says
what group 116 (tests/PresetsDelayTests.inc) measures for each preset, at 48 kHz with no host (synced times at
120 BPM). The sources named in each "basis" are listed in docs/presets/RESEARCH-dynamics.md, section 4. Presets already in the files
keep their names, former names, categories and descriptions.

Intents:
  {"lag": [samples]}            a pure delay: the output is the input moved by exactly so many samples
  {"first": [ms, tol]}          the first echo of an impulse at ms, within tol ms
  {"firstR": [ms, tol]}         the right side's first echo
  {"next": [lo, hi]}            the second echo against the first, dB (each one's level at 1 kHz, within 4 ms of its peak)
  {"single": [hi]}              no later echo louder than hi dB against the first (at 1 kHz)
  {"pingpong": []}              the first echo on the left alone, the second on the right alone
  {"darker": [db]}              the second echo's share above 3 kHz at least db under the first echo's
  {"comb": [hz, pct]}           the strongest resonance near hz, within pct percent
  {"flat": [db]}                an all-pass: magnitude within db of flat, 30 Hz to 18 kHz
  {"cycle": [seconds, pct]}     a flanger's sweep repeats every so many seconds, within pct percent
  {"notch": [db]}               a flanger's comb swings a 3 kHz tone's level by db or more
Several keys in one intent are all checked.
"""

import json, os, sys

VOC, DRUM, BASS, GTR, KEYS = "Vocals", "Drums", "Bass", "Guitars", "Keys & Synths"
DIAL, CREA, UTIL, START = "Post & Dialogue", "Creative", "Utility", "Starting Points"

ORIG = "Tonkori's original set"
SRC = {
    "D1": "Wallach, Newman and Rosenzweig, 'The Precedence Effect in Sound Localization', 1949",
    "D2": "encyclopaedia entry 'Precedence effect' (Haas: one sound up to about 30-40 ms)",
    "D3": "Sound On Sound, 'Six Practical Uses For Delay'",
    "D4": "Sweetwater, 'Supercharge Your Vocals with Delay Processing' (slapback 60-140 ms)",
    "D5": "PreSonus, 'Delay Time' (slap-back 30-100 ms)",
    "D6": "Sweetwater, 'Musical Formulas for Delay Times' (60000 / BPM ms a beat)",
    "D7": "Sound On Sound, 'Using Your Plug-in Delay Effects'",
    "D8": "Smith, 'Physical Audio Signal Processing' (feedback comb and all-pass filters)",
    "D9": "Schroeder and Logan, 'Colorless Artificial Reverberation', JAES 1961",
    "D10": "Sound On Sound, 'Vintage FX: Faking Tape Loop Echo'",
    "D11": "Apple, Logic Tape Delay (filters in the feedback loop act more on each repeat)",
    "D12": "Premier Guitar, 'Get More Out of Your Flanger' (0.5-10 ms)",
    "D13": "Sound On Sound, 'Vintage Flanging'",
    "D14": "MusicRadar, modulation effects guide (flanger up to 10 ms; chorus 20-50 ms)",
    "P1": "speed of sound, 343 m/s at 20 C",
    "P2": "25 fps video, 40 ms a frame",
}

def basis(text, *refs):
    return text + " (" + "; ".join(SRC[r] for r in refs) + ")."

B = {
    "SLAP": basis("Slapback: one short repeat", "D3", "D4", "D5"),
    "TEMPO": basis("Tempo delay: 60000 / BPM ms a beat, at the session tempo", "D6", "D7"),
    "HAAS": basis("The precedence effect: a copy within about 30 ms is heard as one sound", "D1", "D2"),
    "SOS": basis("Delay = distance / speed of sound", "P1"),
    "FRAME": basis("Picture sync: whole frames at 25 fps", "P2"),
    "COMB": basis("Feedback comb filter: resonance at 1 / delay", "D8"),
    "AP": basis("Schroeder all-pass diffuser", "D9", "D8"),
    "TAPE": basis("Tape echo: each repeat loses top and wavers in pitch", "D10", "D11"),
    "PING": basis("Ping-pong delay: repeats alternate left and right", "D7"),
    "FLANGE": basis("Flanging: a delay under about 10 ms swept against the dry signal", "D12", "D14"),
    "TZ": basis("Through-zero tape flanging: the two copies cancel where they cross", "D13"),
    "CHORUS": basis("Toward the chorus range: a longer swept delay, little feedback", "D14"),
}

# the second echo against the first, at 1 kHz, by what the description says (the feedback a repeat is played with)
ONE_TWO = [-20, -11]    # "one or two", "a repeat": feedback 10 to 25 %
FEW = [-13, -6]         # repeats, "a few", "quick": feedback 25 to 50 %
LONG = [-6, -0.5]       # "long", "fade slowly", "pile up", "a stutter": feedback 50 % and over
SLAP = [-18]            # a slap: one echo, any later one 18 dB or more under it
# a flanger's comb at 3 kHz over its sweep, by what the description says: "subtle", "slight", "faint" 1 dB or more; a low
# mix 2; "quick", "shallow", "swirl", "drift" 3; a nasal or feedback-coloured pass 4; a sweep, a jet 5; through zero,
# where the two copies cancel, 12

# fx.delay: mode 0 Delay, 1 Echo, 2 Comb, 3 All-pass. note: 0 1/64, 1 1/32, 2 1/16 T, 3 1/16, 4 1/16 D, 5 1/8 T,
# 6 1/8, 7 1/8 D, 8 1/4 T, 9 1/4, 10 1/4 D, 11 1/2, 12 1/2 D, 13 1 bar
DELAY_NOTES = [1/16, 1/8, 1/6, 1/4, 3/8, 1/3, 1/2, 3/4, 2/3, 1.0, 1.5, 2.0, 3.0, 4.0]
# fx.echo notes: 0 1/32, 1 1/16 T, 2 1/16, 3 1/16 D, 4 1/8 T, 5 1/8, 6 1/8 D, 7 1/4 T, 8 1/4, 9 1/4 D, 10 1/2, 11 1 bar
ECHO_NOTES = [1/8, 1/6, 1/4, 3/8, 1/3, 1/2, 3/4, 2/3, 1.0, 1.5, 2.0, 4.0]
# fx.flanger notes as fx.delay's

def P(name, cat, desc, basis, values, intent, tags=None):
    return {"name": name, "category": cat, "description": desc, "basis": basis, "tags": tags or [], "values": values, "intent": intent}

DELAY = [
    # existing
    P("Align 1 m Further", UTIL, "Delays by the time sound takes to travel one metre (2.92 ms).", B["SOS"], {"time": 2.915452, "unit": 1},
      {"first": [2.92, 0.03]}),
    P("Slap Back", VOC, "A single short echo around 110 ms.", B["SLAP"], {"mode": 1, "time": 110, "gain": 0.45, "damp": 7000},
      {"first": [110, 0.05], "single": SLAP}),
    P("Quarter Note Echo", CREA, "Echoes on the quarter note at the session tempo.", B["TEMPO"], {"mode": 1, "sync": 1, "note": 9, "gain": 0.5, "fb": 0.35, "damp": 5000},
      {"first": [500, 0.05], "next": FEW, "darker": [1]}),
    P("Dotted Eighth", GTR, "Dotted-eighth echoes at the session tempo.", B["TEMPO"], {"mode": 1, "sync": 1, "note": 7, "gain": 0.5, "fb": 0.4, "damp": 4500, "link": 0},
      {"first": [375, 0.05], "next": FEW, "darker": [1]}),
    P("Comb 220 Hz", CREA, "A comb filter tuned to 220 Hz: metallic resonance.", B["COMB"], {"mode": 2, "time": 4.545455, "gain": 0.9},
      {"comb": [220, 1.0]}),
    P("All-Pass Diffuser", CREA, "An all-pass that smears transients without colouring the tone.", B["AP"], {"mode": 3, "time": 7.3, "gain": 0.6},
      {"flat": [0.1]}),
    # new: alignment and timing
    P("Nudge 1 ms Later", UTIL, "Moves a track 1 ms later: 48 samples at 48 kHz, shown in samples. Use Time for finer steps.", ORIG, {"time": 1.0, "unit": 2},
      {"lag": [48]}),
    P("Align 3 m Further", UTIL, "Delays by the time sound takes to travel three metres (8.75 ms): a spot mic to the main pair.", B["SOS"],
      {"time": 8.746356, "unit": 1}, {"first": [8.75, 0.03]}),
    P("Align 10 m Further", UTIL, "Delays by ten metres of air (29.15 ms): a delay tower or a distant mic to the main pair.", B["SOS"],
      {"time": 29.154519, "unit": 1}, {"first": [29.15, 0.03]}),
    P("One Frame 25 fps", DIAL, "Delays sound by one frame at 25 fps (40 ms) to match a late picture.", B["FRAME"], {"time": 40.0},
      {"lag": [1920]}),
    P("Two Frames 25 fps", DIAL, "Delays sound by two frames at 25 fps (80 ms) to match a late picture.", B["FRAME"], {"time": 80.0},
      {"lag": [3840]}),
    P("Mono Widener 12 ms", KEYS, "The right side 12 ms late: a mono part spreads wide. Check it in mono for combing.", B["HAAS"],
      {"time": 0.0, "timeR": 12.0, "link": 0}, {"firstR": [12, 0.05]}),
    P("Mono Widener 25 ms", GTR, "The right side 25 ms late: a wider spread, still heard as one sound. Check it in mono.", B["HAAS"],
      {"time": 0.0, "timeR": 25.0, "link": 0}, {"firstR": [25, 0.05]}),
    P("Double Track 30 ms", VOC, "A second copy 30 ms behind, a little quieter: a quick double. Lower Delay gain to taste.", B["HAAS"],
      {"mode": 1, "time": 30.0, "gain": 0.7}, {"first": [30, 0.05], "single": SLAP}),
    # new: slaps
    P("Snare Slap 90 ms", DRUM, "One short slap behind the snare, a little dull. Raise Delay gain for more.", B["SLAP"],
      {"mode": 1, "time": 90, "gain": 0.35, "damp": 9000}, {"first": [90, 0.05], "single": SLAP}),
    P("Rockabilly Slap 130 ms", GTR, "A loud single slap at 130 ms for a twangy guitar or a vocal.", B["SLAP"],
      {"mode": 1, "time": 130, "gain": 0.6, "damp": 6000}, {"first": [130, 0.05], "single": SLAP}),
    P("Vocal Slap Dark", VOC, "A quiet, dark single echo at 160 ms that thickens a vocal without a tail.", B["SLAP"],
      {"mode": 1, "time": 160, "gain": 0.3, "damp": 3500}, {"first": [160, 0.05], "single": SLAP}),
    # new: tempo echoes
    P("Eighth Note Echo", CREA, "Echoes on the eighth note at the session tempo, a few repeats.", B["TEMPO"],
      {"mode": 1, "sync": 1, "note": 6, "gain": 0.45, "fb": 0.3, "damp": 6000}, {"first": [250, 0.05], "next": FEW}),
    P("Half Note Throw", VOC, "One or two long echoes on the half note: a throw at the end of a line.", B["TEMPO"],
      {"mode": 1, "sync": 1, "note": 11, "gain": 0.4, "fb": 0.25, "damp": 4000}, {"first": [1000, 0.05], "next": ONE_TWO}),
    P("Triplet Eighth Echo", CREA, "Echoes on the eighth-note triplet at the session tempo: a shuffle.", B["TEMPO"],
      {"mode": 1, "sync": 1, "note": 5, "gain": 0.45, "fb": 0.3, "damp": 7000}, {"first": [166.67, 0.05], "next": FEW}),
    P("Sixteenth Stutter", CREA, "Fast sixteenth-note repeats with high feedback: a stutter. Lower Feedback to shorten it.", B["TEMPO"],
      {"mode": 1, "sync": 1, "note": 3, "gain": 0.5, "fb": 0.6, "damp": 9000}, {"first": [125, 0.05], "next": LONG}),
    P("One Bar Echo", CREA, "One echo a bar later at the session tempo, then a few more.", B["TEMPO"],
      {"mode": 1, "sync": 1, "note": 13, "gain": 0.4, "fb": 0.3, "damp": 5000}, {"first": [2000, 0.05]}),
    P("Quarter Feedback Wash", CREA, "Quarter-note echoes that pile up dark and long. Lower Feedback before it builds too far.", B["TEMPO"],
      {"mode": 1, "sync": 1, "note": 9, "gain": 0.45, "fb": 0.8, "damp": 2500}, {"first": [500, 0.05], "next": LONG, "darker": [2]}),
    # new: fixed-time echoes
    P("Room Echo 60 ms", DRUM, "Quick repeats at 60 ms: a small hard room behind a drum.", B["SLAP"],
      {"mode": 1, "time": 60, "gain": 0.35, "fb": 0.4, "damp": 6000}, {"first": [60, 0.05], "next": FEW}),
    P("Canyon 800 ms", CREA, "Long, darkening echoes 800 ms apart: a canyon. Shorten Time for a smaller place.", ORIG,
      {"mode": 1, "time": 800, "gain": 0.5, "fb": 0.6, "damp": 3000}, {"first": [800, 0.05], "next": LONG, "darker": [1]}),
    P("Dub Delay Dark", CREA, "Dark repeats at 430 ms that fade slowly: a dub echo send.", ORIG,
      {"mode": 1, "time": 430, "gain": 0.6, "fb": 0.65, "damp": 2200}, {"first": [430, 0.05], "next": LONG, "darker": [2]}),
    P("Stereo Offset Echo", KEYS, "Left echoes at 250 ms and right at 333 ms: repeats that never line up.", ORIG,
      {"mode": 1, "time": 250, "timeR": 333, "link": 0, "gain": 0.45, "fb": 0.3, "damp": 6000}, {"first": [250, 0.05], "firstR": [333, 0.05]}),
    P("Wide Guitar Echo", GTR, "Left echoes at 300 ms and right at 450 ms with feedback: a wide guitar.", ORIG,
      {"mode": 1, "time": 300, "timeR": 450, "link": 0, "gain": 0.5, "fb": 0.35, "damp": 5000}, {"first": [300, 0.05], "firstR": [450, 0.05]}),
    # new: combs and all-passes
    P("Comb 110 Hz", CREA, "A comb filter tuned to 110 Hz (A2): a deep metallic drone.", B["COMB"], {"mode": 2, "time": 9.090909, "gain": 0.85},
      {"comb": [110, 1.0]}),
    P("Comb 440 Hz", CREA, "A comb filter tuned to 440 Hz (A4): a bright ring.", B["COMB"], {"mode": 2, "time": 2.272727, "gain": 0.8},
      {"comb": [440, 1.0]}),
    P("Metallic Comb 1 kHz", CREA, "A comb at 1 kHz with its highs softened: a tin can.", B["COMB"], {"mode": 2, "time": 1.0, "gain": 0.8, "damp": 12000},
      {"comb": [1000, 1.5]}),
    P("Hollow Tube 330 Hz", CREA, "A gentle comb at 330 Hz, darker: a voice down a tube.", B["COMB"], {"mode": 2, "time": 3.030303, "gain": 0.7, "damp": 8000},
      {"comb": [330, 1.5]}),
    P("Diffuser Short 3.7 ms", CREA, "A short all-pass (100 ms / 27): softens a transient's click without changing the tone.", B["AP"],
      {"mode": 3, "time": 3.7, "gain": 0.5}, {"flat": [0.1]}),
    P("Diffuser Long 11 ms", CREA, "A longer all-pass (100 ms / 9): a hit becomes a quick flutter; steady tones keep their level.", B["AP"],
      {"mode": 3, "time": 11.1, "gain": 0.7}, {"flat": [0.1]}),
    P("Phase Smear 1.3 ms", UTIL, "A very short all-pass that turns phase without touching level: test phase alignment.", B["AP"], {"mode": 3, "time": 1.3, "gain": 0.4},
      {"flat": [0.1]}),
]

# fx.echo defaults: time 350, sync 0, note 8, fb 35, ping 0, lowCut 120, highCut 6000, char 0, drive 30, flutter 25, mix 30
ECHO = [
    P("Slap", VOC, "A single short slap echo.", B["SLAP"], {"time": 115, "fb": 8, "highCut": 7000, "mix": 25},
      {"first": [115, 0.1], "single": SLAP}),
    P("Quarter Notes", CREA, "Repeats on the quarter note at the session tempo.", B["TEMPO"], {"sync": 1, "note": 8, "fb": 35, "mix": 25},
      {"first": [500, 0.1], "next": FEW}),
    P("Dotted Ping-Pong", GTR, "Dotted-eighth repeats bouncing left and right.", B["PING"], {"sync": 1, "note": 6, "fb": 42, "ping": 1, "mix": 28},
      {"first": [375, 0.1], "pingpong": []}),
    P("Worn Warm Tape", CREA, "Tape echo with wow, flutter and dark repeats.", B["TAPE"],
      {"char": 1, "time": 380, "fb": 45, "drive": 55, "flutter": 45, "highCut": 3800, "lowCut": 180, "mix": 30},
      {"first": [380, 3.0], "darker": [2]}),
    P("Tape on the Edge", CREA, "Feedback near self-oscillation: the echoes build.", B["TAPE"],
      {"char": 1, "time": 260, "fb": 88, "drive": 70, "flutter": 30, "highCut": 3200, "mix": 35},
      {"first": [260, 2.0]}),
    P("Wide and Dark", CREA, "Wide stereo repeats with the highs rolled off.", B["PING"], {"time": 520, "fb": 50, "ping": 1, "highCut": 2500, "lowCut": 250, "mix": 30},
      {"first": [520, 0.1], "pingpong": []}),
    # new: vocals
    P("Vocal Eighth Echo", VOC, "Light eighth-note repeats under a vocal at the session tempo. Set Mix for how much you hear.", B["TEMPO"],
      {"sync": 1, "note": 5, "fb": 28, "mix": 20, "highCut": 5000}, {"first": [250, 0.1], "next": FEW}),
    P("Vocal Quarter Throw", VOC, "Quarter-note repeats with the lows and highs cut: a throw that clears the vocal's body.", B["TEMPO"],
      {"sync": 1, "note": 8, "fb": 30, "mix": 22, "lowCut": 300, "highCut": 4500}, {"first": [500, 0.1], "darker": [0.5]}),
    P("Vocal Half Note Tail", VOC, "A long half-note tail behind a ballad vocal. Lower Feedback for fewer repeats.", B["TEMPO"],
      {"sync": 1, "note": 10, "fb": 60, "mix": 18, "highCut": 4000}, {"first": [1000, 0.1], "next": LONG}),
    P("Slap 140 ms Warm", VOC, "A warm tape slap at 140 ms with one faint repeat.", B["SLAP"],
      {"time": 140, "fb": 10, "highCut": 4000, "char": 1, "drive": 40, "flutter": 15, "mix": 22}, {"first": [140, 1.0], "single": SLAP}),
    P("Dialogue Distant PA", DIAL, "A narrow, bouncing slap: a voice over a distant public-address system.", ORIG,
      {"time": 160, "fb": 30, "lowCut": 300, "highCut": 3500, "mix": 25}, {"first": [160, 0.1], "next": FEW}),
    # new: tempo
    P("Dotted Quarter Echo", CREA, "Repeats on the dotted quarter at the session tempo: across the beat.", B["TEMPO"],
      {"sync": 1, "note": 9, "fb": 35, "mix": 25, "highCut": 5500}, {"first": [750, 0.1]}),
    P("Triplet Quarter Echo", CREA, "Repeats on the quarter-note triplet: a lilt against a straight beat.", B["TEMPO"],
      {"sync": 1, "note": 7, "fb": 35, "mix": 25, "highCut": 6500}, {"first": [333.33, 0.1]}),
    P("Sixteenth Ripple", CREA, "Fast sixteenth repeats that ripple and fade.", B["TEMPO"],
      {"sync": 1, "note": 2, "fb": 45, "mix": 25, "highCut": 8000}, {"first": [125, 0.1], "next": FEW}),
    P("Thirty-Second Buzz", CREA, "Repeats on the thirty-second note with high feedback: a metallic buzz.", B["TEMPO"],
      {"sync": 1, "note": 0, "fb": 70, "mix": 30, "highCut": 9000}, {"first": [62.5, 0.1]}),
    P("One Bar Repeat", CREA, "One repeat a bar later, then a few: a phrase answers itself.", B["TEMPO"],
      {"sync": 1, "note": 11, "fb": 30, "mix": 30, "highCut": 5000}, {"first": [2000, 0.2]}),
    # new: slaps and clean echoes
    P("Slap 90 ms Bright", GTR, "A bright single slap at 90 ms for a twangy guitar.", B["SLAP"],
      {"time": 90, "fb": 5, "highCut": 12000, "lowCut": 80, "mix": 30}, {"first": [90, 0.1], "single": SLAP}),
    P("Tape Slap", GTR, "A tape slap at 120 ms with a little wow.", B["SLAP"],
      {"char": 1, "time": 120, "fb": 8, "flutter": 35, "mix": 28}, {"first": [120, 1.5], "single": SLAP}),
    P("Clean Repeats 250 ms", START, "Full-range digital repeats every 250 ms: a neutral start. Set Time, then Feedback.", ORIG,
      {"time": 250, "fb": 35, "lowCut": 20, "highCut": 20000, "mix": 30}, {"first": [250, 0.1], "next": FEW}),
    P("Clean Repeats 500 ms", START, "Full-range digital repeats every 500 ms.", ORIG,
      {"time": 500, "fb": 45, "lowCut": 20, "highCut": 20000, "mix": 30}, {"first": [500, 0.1], "next": FEW}),
    # new: tape
    P("Tape Echo Quarter", CREA, "Tape repeats on the quarter note, wobbling a little.", B["TAPE"],
      {"char": 1, "sync": 1, "note": 8, "fb": 40, "flutter": 30, "mix": 28}, {"first": [500, 3.0], "darker": [1]}),
    P("Tape Space Long", CREA, "Long, dark, driven tape repeats at 650 ms that drift.", B["TAPE"],
      {"char": 1, "time": 650, "fb": 60, "flutter": 50, "drive": 50, "highCut": 3000, "mix": 30}, {"first": [650, 4.0], "darker": [2]}),
    P("Lo-Fi Radio Echo", CREA, "Narrow, driven tape repeats: an old radio's echo.", B["TAPE"],
      {"char": 1, "time": 220, "fb": 50, "drive": 70, "lowCut": 400, "highCut": 3000, "mix": 30}, {"first": [220, 2.0]}),
    P("Telephone Echo", CREA, "Repeats squeezed into the telephone band, 600 Hz to 2.5 kHz.", ORIG,
      {"time": 300, "fb": 40, "lowCut": 600, "highCut": 2500, "mix": 30}, {"first": [300, 0.1], "darker": [1]}),
    # new: ping-pong
    P("Ping-Pong Eighths", CREA, "Eighth-note repeats bouncing left and right at the session tempo.", B["PING"],
      {"sync": 1, "note": 5, "fb": 45, "ping": 1, "mix": 28}, {"first": [250, 0.1], "pingpong": []}),
    P("Ping-Pong Quarters", KEYS, "Quarter-note repeats bouncing left and right, a little dark.", B["PING"],
      {"sync": 1, "note": 8, "fb": 40, "ping": 1, "mix": 28, "highCut": 4000}, {"first": [500, 0.1], "pingpong": []}),
    P("Ping-Pong Triplets", CREA, "Eighth-note triplet repeats bouncing left and right.", B["PING"],
      {"sync": 1, "note": 4, "fb": 50, "ping": 1, "mix": 28}, {"first": [166.67, 0.1], "pingpong": []}),
    P("Synth Echo Wide", KEYS, "Wide repeats at 333 ms for a synth lead or pad.", B["PING"],
      {"time": 333, "fb": 55, "ping": 1, "mix": 35, "highCut": 7000}, {"first": [333, 0.1], "pingpong": []}),
    # new: instruments
    P("Snare Echo Dotted 16th", DRUM, "A dotted-sixteenth repeat behind the snare at the session tempo.", B["TEMPO"],
      {"sync": 1, "note": 3, "fb": 20, "mix": 20, "highCut": 7000}, {"first": [187.5, 0.1], "next": ONE_TWO}),
    P("Drum Room Slap", DRUM, "A quick quiet slap at 70 ms: a small room around the kit.", B["SLAP"],
      {"time": 70, "fb": 9, "mix": 15, "highCut": 8000}, {"first": [70, 0.1], "single": SLAP}),
    P("Bass Echo Low Cut", BASS, "Eighth-note repeats with the lows cut, so the bass stays solid underneath.", B["TEMPO"],
      {"sync": 1, "note": 5, "fb": 25, "mix": 15, "lowCut": 400}, {"first": [250, 0.1]}),
    P("Lead Synth Dotted", KEYS, "Dotted-eighth repeats for a synth lead, bright and long.", B["TEMPO"],
      {"sync": 1, "note": 6, "fb": 60, "mix": 30, "highCut": 9000}, {"first": [375, 0.1], "next": LONG}),
    P("Ambient Wash 1 s", CREA, "Dark repeats a second apart that blur into a wash.", ORIG,
      {"time": 1000, "fb": 75, "highCut": 2500, "mix": 40}, {"first": [1000, 0.1], "next": LONG, "darker": [2]}),
]

# fx.flanger defaults: rate 0.25, depth 2, delay 1, fb 0.5, mix 50, phase 90, wave 0, sync 0, note 13, tz 0
FLANGER = [
    P("Jet Sweep", CREA, "A slow, deep sweep with feedback: the classic jet.", B["FLANGE"], {"rate": 0.15, "depth": 4, "delay": 0.5, "fb": 0.75, "mix": 50},
      {"cycle": [6.667, 4], "notch": [5]}),
    P("Subtle Motion", CREA, "A slight, slow movement for width and life.", B["FLANGE"], {"rate": 0.3, "depth": 1.5, "delay": 2, "fb": 0.2, "mix": 35},
      {"cycle": [3.333, 4], "notch": [1]}),
    P("Hollow Sweep", CREA, "Negative feedback for a hollow, nasal sweep.", B["FLANGE"], {"rate": 0.2, "depth": 3, "delay": 1, "fb": -0.7, "mix": 50},
      {"cycle": [5.0, 4], "notch": [5]}),
    P("Through Zero", CREA, "Through-zero flanging, as two tape machines.", B["TZ"], {"tz": 1, "rate": 0.1, "depth": 2, "delay": 2, "fb": 0, "mix": 100},
      {"cycle": [10.0, 4], "notch": [12]}),
    P("Slow Jet 8 s", CREA, "A very slow, deep jet: one sweep every eight seconds.", B["FLANGE"], {"rate": 0.125, "depth": 5, "delay": 0.7, "fb": 0.8, "mix": 50},
      {"cycle": [8.0, 4], "notch": [5]}),
    P("Bar Sweep Synced", CREA, "One sweep a bar at the session tempo.", B["FLANGE"], {"sync": 1, "note": 13, "depth": 3, "fb": 0.6, "mix": 50},
      {"cycle": [2.0, 4], "notch": [5]}),
    P("Half Note Sweep", CREA, "One sweep each half note at the session tempo.", B["FLANGE"], {"sync": 1, "note": 11, "depth": 2.5, "fb": 0.5, "mix": 50},
      {"cycle": [1.0, 4], "notch": [5]}),
    P("Quarter Note Wobble", CREA, "A quick shallow sweep on each beat at the session tempo.", B["FLANGE"], {"sync": 1, "note": 9, "depth": 1.0, "fb": 0.3, "mix": 45},
      {"cycle": [0.5, 4], "notch": [3]}),
    P("Metallic Ring", CREA, "A short delay with strong feedback: a ringing metallic sweep.", B["FLANGE"], {"rate": 0.4, "depth": 0.8, "delay": 0.3, "fb": 0.9, "mix": 50},
      {"cycle": [2.5, 4], "notch": [5]}),
    P("Nasal Hollow Fast", CREA, "Negative feedback swept quickly: a nasal, vowel-like hollow.", B["FLANGE"], {"rate": 1.2, "depth": 1.5, "delay": 1, "fb": -0.85, "mix": 50},
      {"cycle": [0.8333, 4], "notch": [4]}),
    P("Gentle Shimmer", GTR, "A light, slow shimmer on a clean guitar.", B["FLANGE"], {"rate": 0.5, "depth": 0.6, "delay": 3, "fb": 0.1, "mix": 30},
      {"cycle": [2.0, 4], "notch": [1]}),
    P("Guitar Classic Sweep", GTR, "A medium sweep with some feedback on an electric guitar.", B["FLANGE"], {"rate": 0.3, "depth": 3, "delay": 1.5, "fb": 0.55, "mix": 50},
      {"cycle": [3.333, 4], "notch": [5]}),
    P("Drum Bus Jet", DRUM, "A slow jet over the drums; set Mix lower to keep the punch.", B["FLANGE"], {"rate": 0.2, "depth": 4, "delay": 0.4, "fb": 0.7, "mix": 40},
      {"cycle": [5.0, 4], "notch": [5]}),
    P("Hi-Hat Swirl", DRUM, "A quicker, light swirl on hi-hats and overheads.", B["FLANGE"], {"rate": 0.8, "depth": 1.2, "delay": 0.5, "fb": 0.4, "mix": 45},
      {"cycle": [1.25, 4], "notch": [3]}),
    P("Vocal Space Motion", VOC, "A slow, faint movement that keeps a held vocal note alive.", B["FLANGE"], {"rate": 0.25, "depth": 0.8, "delay": 2.5, "fb": 0.15, "mix": 25},
      {"cycle": [4.0, 4], "notch": [1]}),
    P("Bass Flange Low Mix", BASS, "A slow sweep mixed low so the bass keeps its weight.", B["FLANGE"], {"rate": 0.18, "depth": 2, "delay": 1.2, "fb": 0.35, "mix": 30},
      {"cycle": [5.556, 4], "notch": [2]}),
    P("Synth Pad Drift", KEYS, "A very slow triangle-shaped drift on a pad.", B["FLANGE"], {"rate": 0.1, "depth": 3.5, "delay": 2, "fb": 0.4, "mix": 45, "wave": 1},
      {"cycle": [10.0, 4], "notch": [3]}),
    P("Triangle Sweep", CREA, "A triangle-shaped sweep: even speed up and down.", B["FLANGE"], {"wave": 1, "rate": 0.35, "depth": 3, "delay": 0.8, "fb": 0.6, "mix": 50},
      {"cycle": [2.857, 4], "notch": [5]}),
    P("Wide Stereo Sweep", CREA, "The two sides swept in opposite phase: the sweep moves across the stereo field.", B["FLANGE"],
      {"phase": 180, "rate": 0.3, "depth": 2.5, "delay": 1, "fb": 0.5, "mix": 50}, {"cycle": [3.333, 4], "notch": [5]}),
    P("Mono Sweep", CREA, "Both sides swept together: the sweep stays in the middle and survives mono.", B["FLANGE"],
      {"phase": 0, "rate": 0.3, "depth": 2.5, "delay": 1, "fb": 0.5, "mix": 50}, {"cycle": [3.333, 4], "notch": [5]}),
    P("Through Zero Fast", CREA, "Through-zero flanging, quicker: the sweep cancels at the top of each pass.", B["TZ"],
      {"tz": 1, "rate": 0.5, "depth": 1.5, "delay": 1.5, "fb": 0, "mix": 100}, {"cycle": [2.0, 4], "notch": [12]}),
    P("Through Zero Feedback", CREA, "Through-zero flanging with feedback: a sharper, ringing pass.", B["TZ"],
      {"tz": 1, "rate": 0.15, "depth": 3, "delay": 3, "fb": 0.5, "mix": 100}, {"cycle": [6.667, 4], "notch": [4]}),
    P("Chorus-Like Flange", KEYS, "A longer delay with little feedback: closer to a chorus than a jet.", B["CHORUS"],
      {"delay": 8, "depth": 3, "rate": 0.6, "fb": 0.1, "mix": 40}, {"cycle": [1.667, 4], "notch": [2]}),
    P("Fast Warble", CREA, "A quick, shallow warble at 3 Hz.", B["FLANGE"], {"rate": 3, "depth": 0.5, "delay": 0.5, "fb": 0.3, "mix": 50},
      {"cycle": [0.3333, 5], "notch": [3]}),
]

PLUGINS = {"fx.delay": (DELAY, 30), "fx.echo": (ECHO, 30), "fx.flanger": (FLANGER, 24)}

def main():
    root = sys.argv[1] if len(sys.argv) > 1 else "."
    intents = {}
    for pid, (rows, least) in PLUGINS.items():
        names = [r["name"] for r in rows]
        assert len(rows) >= least, (pid, len(rows))
        assert len(set(names)) == len(names), (pid, [n for n in names if names.count(n) > 1])
        for r in rows:
            assert 0 < len(r["description"]) <= 140, (pid, r["name"], len(r["description"]))
        path = os.path.join(root, "resources", "presets", pid + ".json")
        formerly = {}
        if os.path.exists(path):                      # names the presets had before keep finding them
            for q in json.load(open(path, encoding="utf-8"))["presets"]:
                if q.get("formerly"): formerly[q["name"]] = q["formerly"]
        presets = []
        for r in rows:
            q = {"name": r["name"]}
            if r["name"] in formerly: q["formerly"] = formerly[r["name"]]
            q.update({k: r[k] for k in ("category", "description", "basis", "tags", "values")})
            presets.append(q)
        with open(path, "w", encoding="utf-8") as f:
            json.dump({"plugin": pid, "format": 1, "presets": presets}, f, indent=2, ensure_ascii=False)
            f.write("\n")
        intents[pid] = {r["name"]: r["intent"] for r in rows}
    os.makedirs(os.path.join(root, "tests", "presets"), exist_ok=True)
    with open(os.path.join(root, "tests", "presets", "delay-intents.json"), "w", encoding="utf-8") as f:
        json.dump(intents, f, indent=1, ensure_ascii=False)
        f.write("\n")
    print({pid: len(rows) for pid, (rows, _) in PLUGINS.items()})

if __name__ == "__main__":
    main()
