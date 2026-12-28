#!/usr/bin/env python3
"""Reads the Tonkori DAW source tree and writes the User's Manual's reference data, so the manual's
tables are never retyped: every menu and command with its keys in the four shortcut sets, the eight
interface schemes, the Modulor measures and the edition line.

usage: build_ref.py <repo root> <manual site folder>

Writes into <site>/ref/: menus.json, schemes.json, measures.json, edition.json and schemes.css.
The parsing follows scripts/make-booklet.py (the shortcut booklet's generator) so both agree with the app.
"""
import re, sys, json, os, datetime, subprocess

root, site = sys.argv[1], sys.argv[2]
ref = os.path.join(site, 'ref')
os.makedirs(ref, exist_ok=True)
read = lambda p: open(os.path.join(root, p), encoding='utf-8').read()

# ------------------------------------------------------------------ keys (as make-booklet.py)
SPECIAL = {'spaceKey': 'Space', 'returnKey': 'Return', 'escapeKey': 'Esc', 'backspaceKey': 'Delete', 'deleteKey': 'Fwd Delete',
           'leftKey': '←', 'rightKey': '→', 'upKey': '↑', 'downKey': '↓', 'homeKey': 'Home', 'endKey': 'End',
           'pageUpKey': 'Page Up', 'pageDownKey': 'Page Down', 'tabKey': 'Tab',
           'numberPadAdd': 'Keypad +', 'numberPadSubtract': 'Keypad −', 'numberPadDecimalPoint': 'Keypad .'}
MODS = [('ctrl', 'Ctrl'), ('alt', 'Opt'), ('opt', 'Opt'), ('shift', 'Shift'), ('cmd', 'Cmd')]

def parse_key(tok, mods):
    tok = tok.strip()
    m = re.match(r"KP::(\w+)", tok)
    if m:
        name = m.group(1)
        f = re.match(r"F(\d+)Key", name)
        n = re.match(r"numberPad(\d)", name)
        key = 'F' + f.group(1) if f else ('Keypad ' + n.group(1) if n else SPECIAL.get(name, name))
    else:
        c = re.match(r"'(.*)'", tok).group(1).replace("\\'", "'")
        key = c.upper() if c.isalpha() else c
    ms = set()
    for word, label in MODS:
        if re.search(r'\b' + word + r'(Key)?\b', mods):
            ms.add(label)
    return (key, frozenset(ms))

def keys_in(body):
    return [parse_key(k.group(1), k.group(2)) for k in re.finditer(r"KP \((.+?),\s*([^,()]+?),\s*0\)", body)]

def fmt(k):
    key, ms = k
    return ' '.join([m for m in ['Ctrl', 'Opt', 'Shift', 'Cmd'] if m in ms] + [key])

src = read('src/MainComponent.cpp')
table = src[src.index('commandTable()'):src.index('const CommandDef* findCommand')]
commands = {}          # id -> (name, category, live keys)
for m in re.finditer(r'\{\s*Cmd::(\w+(?:\s*\+\s*\d+)?),\s*"([^"]+)",\s*"([^"]+)",\s*\{(.*?)\}\s*\}', table):
    commands[re.sub(r'\s+', '', m.group(1))] = (m.group(2), m.group(3), keys_in(m.group(4)))

prof = read('src/ui/KeyProfiles.h')
def overrides(name):
    i = prof.index('NamedBinding> ' + name)
    j = prof.index('};', i)
    return {m.group(1): keys_in(m.group(2)) for m in re.finditer(r'\{ "([^"]+)",\s*\{(.*?)\} \}', prof[i:j])}

SETS = [('live', {}), ('protools', overrides('protools')), ('logic', overrides('logic')), ('pyramix', overrides('pyramix'))]

def keys_for(ov, name, live):
    if name in ov: return ov[name]
    taken = {k for ks in ov.values() for k in ks}
    return [k for k in live if k not in taken]

def command(cid, shown=None):
    cid = re.sub(r'\s+', '', cid)
    if cid not in commands:
        return {'name': shown or cid, 'keys': {}}
    name, cat, live = commands[cid]
    keys = {}
    for sid, ov in SETS:
        ks = [fmt(k) for k in keys_for(ov, name, live)]
        # Delete and Fwd Delete are the same binding to a reader
        ks = [k for k in ks if not k.endswith('Fwd Delete') and k not in ('Shift +', 'Shift =', '=')]
        if ks: keys[sid] = ks
    return {'name': shown or name, 'keys': keys}

# ------------------------------------------------------------------ the menu bar, read from getMenuForIndex
names = re.search(r'getMenuBarNames\(\)\s*\{\s*return \{([^}]*)\}', src).group(1)
bar = re.findall(r'"([^"]+)"', names)
# Actions and Extensions are made by functions of their own (MainScripting.inc), and the other menus are numbered without them
OWN = ['Actions', 'Extensions']
numbered = [b for b in bar if b not in OWN]
body = src[src.index('PopupMenu MainComponent::getMenuForIndex'):]
body = body[:body.index('\n    return m;')]
cases = re.split(r'\n\s*case (\d+):', body)[1:]

# What the app builds at run time, described once here (the parser cannot read a loop).
DYNAMIC = {
    'New from Template': "Tonkori's eight templates and your own",
    'Open Recent': 'the sessions opened lately',
    'Revert to Backup': "the session's last 30 saved versions",
    'Field Recorder': 'expand a guide clip into its original channels, by timecode',
    'Speech-to-Text': 'Transcribe Selected Clips, Find in Transcripts, Separate Clip by Word; the model and the language',
    'Insert Favourite on Selected Track': 'the plug-ins you marked as favourites',
    'Insert Recent on Selected Track': 'the plug-ins used lately',
    'When a Plug-in Is Both AU and VST3, Use': 'VST3 (needed for Melodyne and ARA) or Audio Unit',
    'Interface Colors': 'Auto (by the hour, Paper / Ink, Glass / Slate), the three light and five dark schemes, Appearance Settings',
    'Waveform Colours': 'Track colour, Frequency colours, Pitch colours',
    'Meter Scale': 'every meter scale, and Reference Level (0 VU at -18, -20, -14, -12 or -9 dBFS)',
    'Text Size': 'four sizes for every window; Larger Text, Smaller Text',
    'Video Tracks': 'new video track, playlists, the Video Universe, Broadcast MXF',
    'Shortcut Set': 'Ableton Live, Pro Tools, Logic Pro, Pyramix',
    'Make Bed': '2.0, 5.1, 7.1, 5.1.4, 7.1.4, 9.1.4, 9.1.6, 22.2',
    'Overs': 'how many full-scale samples in a row light an over: 1 to 10',
    'Macros': 'the macros you recorded or put together',
    'Scripts': 'the scripts you saved from the Script Console',
    'Session Tools': 'the extension that comes with Tonkori, and its four actions; yours stand beside it',
    'Window Configurations': 'save, recall, rename and clear arrangements of the windows',
}

tok = re.compile(r'''
      (?P<add>\badd\s*\(\s*(?P<av>\w+),\s*\{(?P<aids>[^}]*)\}\s*\))
    | (?P<sub>\bsub\s*\(\s*(?P<sv>\w+),\s*"(?P<sname>[^"]+)",\s*\{(?P<sids>[^}]*)\}\s*\))
    | (?P<submenu>(?P<pv>\w+)\.addSubMenu\s*\(\s*"(?P<mname>[^"]+)",\s*(?P<child>\w+))
    | (?P<sep>(?P<sepv>\w+)\.addSeparator\s*\(\))
    | (?P<cmd>(?P<cv>\w+)\.addCommandItem\s*\(\s*&commandManager,\s*(?P<cid>Cmd::\w+(?:\s*\+\s*\w+)?)(?:,\s*"(?P<cname>[^"]+)")?)
    | (?P<item>(?P<iv>\w+)\.addItem\s*\(\s*"(?P<itext>[^"]+)"(?P<irest>[^;]*);)
    | (?P<desk>addDeskViewMenu\s*\(m\))
    | (?P<pan>addPanLawMenu\s*\(m\))
    | (?P<wcfg>addWindowConfigMenu\s*\(m\))
''', re.X)

ids = lambda s: [re.sub(r'^Cmd::', '', x.strip()) for x in s.split(',') if x.strip()]

def parse_case(text):
    menus = {'m': []}
    def into(v): return menus.setdefault(v, [])
    for m in tok.finditer(text):
        if m.group('add'):
            into(m.group('av')).extend(command(i) for i in ids(m.group('aids')))
        elif m.group('sub'):
            into(m.group('sv')).append({'sub': m.group('sname'), 'items': [command(i) for i in ids(m.group('sids'))]})
        elif m.group('submenu'):
            name, child = m.group('mname'), m.group('child')
            node = {'sub': name, 'items': menus.get(child, [])}
            if name in DYNAMIC and not node['items']: node['note'] = DYNAMIC[name]
            elif name in DYNAMIC: node['note'] = DYNAMIC[name]
            into(m.group('pv')).append(node)
        elif m.group('sep'):
            v = into(m.group('sepv'))
            if v and not v[-1].get('sep'): v.append({'sep': True})
        elif m.group('cmd'):
            cid = re.sub(r'^Cmd::', '', m.group('cid'))
            if '+i' in cid.replace(' ', '') or cid.endswith('+ i') or re.search(r'\+\s*[a-z]', cid): continue   # built in a loop: described by its note
            into(m.group('cv')).append(command(cid, m.group('cname')))
        elif m.group('item'):
            text_, rest = m.group('itext'), m.group('irest')
            if 'false, false' in rest: continue                      # a greyed line of information, not a command
            if text_.startswith('None yet') or text_.startswith('Tip') or text_.rstrip().endswith('='): continue
            into(m.group('iv')).append({'name': text_, 'keys': {}})
        elif m.group('desk'):
            layout = [command(c) for c in ['deskFoldTracks', 'deskFoldBuses', 'deskFoldOutputs']] + [{'sep': True}] + \
                     [command(c) for c in ['deskWideStrips', 'deskFoldInserts', 'deskFoldSends']] + [{'sep': True}] + \
                     [command('deskRmsPlus3', 'RMS with +3 dB Alignment'), {'sub': 'Overs', 'items': [], 'note': DYNAMIC['Overs']}]
            into('m').append({'sub': 'Mixer Layout', 'items': layout})
        elif m.group('pan'):
            laws = [command('deskPanLinear', 'Linear (0 dB centre)'), command('deskPanMinus3', '-3 dB centre'),
                    command('deskPanMinus4point5', '-4.5 dB centre'), command('deskPanMinus6', '-6 dB centre')]
            into('m').append({'sub': 'Pan Law', 'items': laws})
        elif m.group('wcfg'):
            into('m').append({'sub': 'Window Configurations', 'items': [], 'note': DYNAMIC['Window Configurations']})
    out = menus['m']
    while out and out[-1].get('sep'): out.pop()
    return out

menus = []
# The application menu (macOS puts these under "Tonkori DAW")
menus.append({'menu': 'Tonkori DAW', 'items': [command('aboutTonkori'), {'sep': True}, command('settings'),
                                              command('shortcutSettings'), command('latencySettings')]})
for i in range(0, len(cases), 2):
    idx, text = int(cases[i]), cases[i + 1]
    text = re.sub(r'#if ! JUCE_MAC.*?#endif', '', text, flags=re.S)      # the Mac build is the one documented
    items = parse_case(text)
    name = numbered[idx]
    if name == 'Plug-ins':                                               # built from the plug-in library at run time
        items = [command('pluginSearch'),
                 {'sub': 'Insert Favourite on Selected Track', 'items': [], 'note': DYNAMIC['Insert Favourite on Selected Track']},
                 {'sub': 'Insert Recent on Selected Track', 'items': [], 'note': DYNAMIC['Insert Recent on Selected Track']},
                 {'sep': True}, command('pluginList'), {'sep': True},
                 command('pluginScanNew'), command('pluginRescanAll'), command('pluginRetryFailed'),
                 {'sub': 'When a Plug-in Is Both AU and VST3, Use', 'items': [], 'note': DYNAMIC['When a Plug-in Is Both AU and VST3, Use']}]
    if name == 'Markers':
        items = [x for x in items if x.get('name') != 'mk'] + [{'sub': 'Go to marker', 'items': [], 'note': "every marker of the session, with its position"}]
    if name == 'Help':
        items = [x for x in items if not str(x.get('name', '')).startswith(('Version', 'Engine'))]
    menus.append({'menu': name, 'items': items})
    if name == bar[bar.index(OWN[0]) - 1]:
        menus.append({'menu': 'Actions', 'items': [command('actionsList'), command('recordMacro'), {'sep': True},
                                                   {'sub': 'Macros', 'items': [], 'note': DYNAMIC['Macros']}, {'sub': 'Scripts', 'items': [], 'note': DYNAMIC['Scripts']},
                                                   {'sep': True}, command('scriptConsole'), command('scriptsFolder')]})
        menus.append({'menu': 'Extensions', 'items': [{'sub': 'Session Tools', 'items': [], 'note': DYNAMIC['Session Tools']}, {'sep': True},
                                                      command('reloadExtensions'), command('extensionsFolder'), command('copyExampleExtension')]})

# Commands with keys that sit in no menu (tools on the toolbar, MIDI editor keys live in the editor)
def walk(items):
    for x in items:
        if 'sub' in x: yield from walk(x['items'])
        elif 'name' in x: yield x['name']
in_menus = {n for mn in menus for n in walk(mn['items'])}
loose = [command(cid) for cid, (name, cat, live) in commands.items() if name not in in_menus and live]
json.dump({'sets': {'live': 'Ableton Live', 'protools': 'Pro Tools', 'logic': 'Logic Pro', 'pyramix': 'Pyramix'},
           'menus': menus, 'unlisted': loose}, open(os.path.join(ref, 'menus.json'), 'w'), ensure_ascii=False, indent=1)

# ------------------------------------------------------------------ schemes and measures, from src/ui/Theme.h
theme = read('src/ui/Theme.h')
fields = ['bg', 'panel', 'panelHi', 'lane', 'laneAlt', 'line', 'lineStrong', 'text', 'textDim', 'textFaint',
          'accent', 'record', 'play', 'warn', 'playhead', 'gain']
tail = ['lightFill', 'lightEdge', 'meterLo', 'meterRef', 'dotOff']
def css(argb):
    a, r, g, b = (argb >> 24) & 255, (argb >> 16) & 255, (argb >> 8) & 255, argb & 255
    return f'#{r:02X}{g:02X}{b:02X}' if a == 255 else f'rgba({r},{g},{b},{a/255:.3f})'
schemes = []
for m in re.finditer(r'\{ "(\w+)", "([^"]+)", (true|false), "(\w+)",\s*(.*?)\},\s*(?=\{ "|\};)', theme[theme.index('palettes()'):theme.index('struct AutoPair')], re.S):
    nums = [int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{8})', m.group(5))]
    s = {'name': m.group(1), 'role': m.group(2), 'light': m.group(3) == 'true', 'clavier': m.group(4)}
    s.update({f: css(v) for f, v in zip(fields, nums[:16])})
    s['tracks'] = [css(v) for v in nums[16:26]]
    s.update({f: css(v) for f, v in zip(tail, nums[26:31])})
    schemes.append(s)
assert len(schemes) == 8, len(schemes)
json.dump(schemes, open(os.path.join(ref, 'schemes.json'), 'w'), indent=1)

red = [int(x) for x in re.search(r'red\[\]\s*=\s*\{([^}]*)\}', theme).group(1).split(',')]
blue = [int(x) for x in re.search(r'blue\[\]\s*=\s*\{([^}]*)\}', theme).group(1).split(',')]
named = {k: int(v) for k, v in re.findall(r'\b(\w+) = (\d+)', theme[theme.index('namespace measure'):theme.index('The ladder value nearest')])}
json.dump({'red': red, 'blue': blue, 'named': named}, open(os.path.join(ref, 'measures.json'), 'w'), indent=1)

def block(s):
    v = [f'--bg:{s["bg"]}', f'--plate:{s["panel"]}', f'--plate-hi:{s["panelHi"]}', f'--lane:{s["lane"]}', f'--lane-alt:{s["laneAlt"]}',
         f'--line:{s["line"]}', f'--line-strong:{s["lineStrong"]}', f'--ink:{s["text"]}', f'--ink-2:{s["textDim"]}', f'--ink-3:{s["textFaint"]}',
         f'--record:{s["record"]}', f'--play:{s["play"]}', f'--ochre:{s["warn"]}', f'--light-fill:{s["lightFill"]}', f'--light-edge:{s["lightEdge"]}',
         f'--meter-ref:{s["meterRef"]}', f'--dot-off:{s["dotOff"]}'] + [f'--t{i}:{c}' for i, c in enumerate(s['tracks'])]
    return ';'.join(v) + f';color-scheme:{"light" if s["light"] else "dark"}'
by = {s['name']: s for s in schemes}
out = ['/* Generated by tools/build_ref.py from src/ui/Theme.h: the app\'s eight schemes, chosen with data-scheme on the root. Do not edit by hand. */']
base = ('/* The page\'s base (Auto: Paper / Ink), for index.html\'s own <style>: */\n'
        ':root{' + block(by['Paper']) + '}\n'
        '@media (prefers-color-scheme: dark){:root:not([data-theme="light"]){' + block(by['Ink']) + '}}\n'
        ':root[data-theme="dark"]{' + block(by['Ink']) + '}\n')
open(os.path.join(ref, 'base-tokens.txt'), 'w').write(base)
out += [f':root[data-scheme="{s["name"]}"]{{' + block(s) + '}' for s in schemes]
open(os.path.join(ref, 'schemes.css'), 'w').write('\n'.join(out) + '\n')

# ------------------------------------------------------------------ the edition line
notes = read('docs/RELEASE-NOTES.md')
build = re.search(r'Build (\d+)', notes).group(1)
version = re.search(r'project\s*\(\s*\w+\s+VERSION\s+([\d.]+)', read('CMakeLists.txt'))
commit = subprocess.run(['git', '-C', root, 'rev-parse', '--short', 'HEAD'], capture_output=True, text=True).stdout.strip()
json.dump({'build': int(build), 'version': version.group(1) if version else '', 'commit': commit,
           'generated': datetime.date.today().isoformat(), 'commands': len(commands)},
          open(os.path.join(ref, 'edition.json'), 'w'), indent=1)
print(f'Build {build}, {len(commands)} commands, {len(menus)} menus, {len(schemes)} schemes, {len(loose)} commands with keys outside the menus')
