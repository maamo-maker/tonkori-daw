#!/usr/bin/env python3
"""Builds the printable shortcut booklet (A5 PDF) from the app's own key tables.

It reads the command table in src/MainComponent.cpp (the Ableton Live set and Tonkori's own
keys) and the Pro Tools / Logic / Pyramix overrides in src/ui/KeyProfiles.h, and resolves each
set exactly as the app does (keysFor): a set's own keys win; a Live key the set uses for
something else is dropped. Used by CI; the PDF ships inside the app and with each release.

usage: make-booklet.py <repo root> <out.pdf> <version>
"""
import re, sys, datetime
from reportlab.lib.pagesizes import A5
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.platypus import (BaseDocTemplate, PageTemplate, Frame, Paragraph, Spacer, Table,
                                TableStyle, PageBreak, Image, KeepTogether)
from reportlab.lib.styles import ParagraphStyle

root, out, version = sys.argv[1], sys.argv[2], (sys.argv[3] if len(sys.argv) > 3 else "")

# ---------------------------------------------------------------------------- parsing
SPECIAL = {
    'spaceKey': 'Space', 'returnKey': 'Return', 'escapeKey': 'Esc', 'backspaceKey': 'Delete', 'deleteKey': 'Fwd Delete',
    'leftKey': '←', 'rightKey': '→', 'upKey': '↑', 'downKey': '↓', 'homeKey': 'Home', 'endKey': 'End',
    'pageUpKey': 'Page Up', 'pageDownKey': 'Page Down', 'tabKey': 'Tab',
    'numberPadAdd': 'Keypad +', 'numberPadSubtract': 'Keypad −', 'numberPadDecimalPoint': 'Keypad .',
}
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

src = open(root + '/src/MainComponent.cpp', encoding='utf-8').read()
table = src[src.index('commandTable()'):]
commands = []   # (name, category, keys)
for m in re.finditer(r'\{\s*Cmd::(\w+),\s*"([^"]+)",\s*"([^"]+)",\s*\{(.*?)\}\s*\},', table):
    commands.append((m.group(2), m.group(3), keys_in(m.group(4))))
    if len(commands) > 400: break

prof = open(root + '/src/ui/KeyProfiles.h', encoding='utf-8').read()
def overrides(name):
    i = prof.index('NamedBinding> ' + name)
    j = prof.index('};', i)
    return {m.group(1): keys_in(m.group(2)) for m in re.finditer(r'\{ "([^"]+)",\s*\{(.*?)\} \}', prof[i:j])}

SETS = [("Ableton Live", "the default set", {}), ("Pro Tools", "", overrides('protools')),
        ("Logic Pro", "", overrides('logic')), ("Pyramix", "", overrides('pyramix'))]

def keys_for(ov, name, live):
    if name in ov: return ov[name]
    taken = {k for ks in ov.values() for k in ks}
    return [k for k in live if k not in taken]

def fmt(k):
    key, ms = k
    order = ['Ctrl', 'Opt', 'Shift', 'Cmd']
    return ' '.join([m for m in order if m in ms] + [key])

ORDER = ["Tonkori", "File", "Edit", "Clip", "Track", "Plug-ins", "Record", "Transport", "Markers", "View", "Window", "Help", "Tools"]
TITLES = {"Tonkori": "Tonkori DAW menu (settings)", "Tools": "Tools"}

# ---------------------------------------------------------------------------- layout
ink, faint, accent = colors.HexColor('#1c1f25'), colors.HexColor('#6b7280'), colors.HexColor('#2f6fd6')
H1 = ParagraphStyle('h1', fontName='Helvetica-Bold', fontSize=20, leading=24, textColor=ink, spaceAfter=6)
H2 = ParagraphStyle('h2', fontName='Helvetica-Bold', fontSize=13, leading=16, textColor=accent, spaceBefore=8, spaceAfter=4)
H3 = ParagraphStyle('h3', fontName='Helvetica-Bold', fontSize=9.5, leading=12, textColor=ink, spaceBefore=6, spaceAfter=2)
BODY = ParagraphStyle('b', fontName='Helvetica', fontSize=8.5, leading=11.5, textColor=ink)
SMALL = ParagraphStyle('s', fontName='Helvetica', fontSize=7.5, leading=10, textColor=faint)
CELL = ParagraphStyle('c', fontName='Helvetica', fontSize=8, leading=10, textColor=ink)
KEYS = ParagraphStyle('k', fontName='Helvetica-Bold', fontSize=8, leading=10, textColor=ink)

def footer(canvas, doc):
    canvas.saveState()
    canvas.setFont('Helvetica', 7)
    canvas.setFillColor(faint)
    canvas.drawString(12 * mm, 8 * mm, "Tonkori DAW " + version + "  ·  keyboard shortcuts")
    canvas.drawRightString(A5[0] - 12 * mm, 8 * mm, str(doc.page))
    canvas.restoreState()

doc = BaseDocTemplate(out, pagesize=A5, leftMargin=12 * mm, rightMargin=12 * mm, topMargin=12 * mm, bottomMargin=14 * mm,
                      title="Tonkori DAW keyboard shortcuts", author="Tonkori DAW")
frame = Frame(doc.leftMargin, doc.bottomMargin, doc.width, doc.height, id='f')
doc.addPageTemplates([PageTemplate(id='p', frames=[frame], onPage=footer)])

story = []
try:
    story.append(Image(root + '/resources/icon.png', width=34 * mm, height=34 * mm))
except Exception:
    pass
story += [Spacer(1, 8 * mm), Paragraph("Keyboard shortcuts", H1),
          Paragraph("Tonkori DAW " + version + "  ·  " + datetime.date.today().strftime('%d %B %Y'), SMALL), Spacer(1, 6 * mm),
          Paragraph("Four sets: <b>Ableton Live</b> (the default), <b>Pro Tools</b>, <b>Logic Pro</b> and <b>Pyramix</b>. "
                    "Switch in <b>Help → Shortcut Set</b> or <b>Tonkori DAW → Settings → Shortcuts</b>, where every key "
                    "can also be changed. This booklet shows each set as it ships; your own changes are kept per set on your Mac.", BODY),
          Spacer(1, 4 * mm),
          Paragraph("Each set starts from the Live keys and puts its own keys on the commands it knows. "
                    "A Live key that a set uses for something else is taken off the other command, so no key ever does two things.", BODY),
          Spacer(1, 4 * mm),
          Paragraph("Keys: <b>Cmd</b> is the Command key, <b>Opt</b> the Option (Alt) key, <b>Ctrl</b> the Control key. Commands without a key are in the menus.", BODY),
          PageBreak()]

# mouse page
story += [Paragraph("Mouse and Smart Tool", H2)]
gestures = [
    ("Clip, top corners", "Drag the fade in / out; Opt-drag bends the curve; double-click opens the fade editor"),
    ("Clip, edges", "Trim; Opt-drag stretches the audio (TCE)"),
    ("Clip, upper half", "Time selection"),
    ("Clip, lower half", "Move; Opt-drag copies"),
    ("Overlap of two clips", "Double-click: crossfade editor (splice point, length, alignment)"),
    ("Gain line", "Click adds a point, drag moves, Opt-click deletes, Cmd-drag moves the whole line, Shift: vertical only"),
    ("Take lane", "Swipe to comp that range onto the main lane; double-click uses the whole take"),
    ("Ruler, marker strip", "Double-click adds or renames a marker, drag moves, Opt-click deletes"),
    ("Ruler, top strip", "Loop range; S (green) and D (red) flags show source-destination points"),
    ("Mixer send", "Drag sets the level (Shift: fine), double-click 0 dB, right-click options"),
    ("Mixer + slot", "Insert menu: Search, Recent, Favourites, categories, vendors, built-ins"),
    ("Right-click", "Context menus on clips, tracks, markers, sends, plug-in slots"),
]
t = Table([[Paragraph(a, KEYS), Paragraph(b, CELL)] for a, b in gestures], colWidths=[38 * mm, doc.width - 38 * mm])
t.setStyle(TableStyle([('VALIGN', (0, 0), (-1, -1), 'TOP'), ('LINEBELOW', (0, 0), (-1, -1), 0.25, colors.HexColor('#d6d9de')),
                       ('TOPPADDING', (0, 0), (-1, -1), 2.5), ('BOTTOMPADDING', (0, 0), (-1, -1), 2.5)]))
story += [t, PageBreak()]

for set_name, note, ov in SETS:
    story.append(Paragraph(set_name + (" <font size=9 color='#6b7280'>(" + note + ")</font>" if note else ""), H1))
    if ov:
        story.append(Paragraph("Keys that differ from the Live set are in <font color='#2f6fd6'><b>blue</b></font>.", SMALL))
    by_cat = {}
    for name, cat, live in commands:
        ks = keys_for(ov, name, live)
        by_cat.setdefault(cat, []).append((name, ks, ks != live))
    for cat in ORDER + sorted(c for c in by_cat if c not in ORDER):
        rows = [(n, ks, changed) for n, ks, changed in by_cat.get(cat, []) if ks]
        if not rows: continue
        data = []
        for n, ks, changed in rows:
            txt = '  or  '.join(fmt(k) for k in ks)
            style = ParagraphStyle('kk', parent=KEYS, textColor=accent if changed and ov else ink)
            data.append([Paragraph(n.replace('...', '…'), CELL), Paragraph(txt, style)])
        def mk (rows_):
            tb = Table(rows_, colWidths=[doc.width * 0.58, doc.width * 0.42])
            tb.setStyle(TableStyle([('VALIGN', (0, 0), (-1, -1), 'TOP'), ('LINEBELOW', (0, 0), (-1, -1), 0.25, colors.HexColor('#d6d9de')),
                                    ('TOPPADDING', (0, 0), (-1, -1), 1.8), ('BOTTOMPADDING', (0, 0), (-1, -1), 1.8),
                                    ('LEFTPADDING', (0, 0), (-1, -1), 2)]))
            return tb
        # the heading stays with its first rows; the rest may flow onto the next page
        story.append(KeepTogether([Paragraph(TITLES.get(cat, cat), H3), mk (data[:4])]))
        if len(data) > 4: story.append(mk (data[4:]))
    story.append(PageBreak())

doc.build(story)
print("booklet: %d commands, %s" % (len(commands), out))
