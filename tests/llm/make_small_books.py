#!/usr/bin/env python3
"""Writes the small books, manuals, scores and downloads that the self-test's group 219 reads (tests/llm/books/). Every word and
note is written for the test. Run by hand when one changes (pip install reportlab pillow). The dates inside are fixed, so that
the same script gives the same files."""
import io, os, sqlite3, struct, zipfile
from reportlab.lib.pagesizes import A5
from reportlab.pdfgen import canvas
from reportlab.lib.utils import ImageReader
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "books")
os.makedirs(HERE, exist_ok=True)
at = lambda *n: os.path.join(HERE, *n)


def put(name, data):
    with open(at(name), "wb") as f:
        f.write(data if isinstance(data, bytes) else data.encode("utf8"))


def pdf(name, title, pages, pictures=()):
    c = canvas.Canvas(at(name), pagesize=A5, invariant=1)
    if title:
        c.setTitle(title)
    for n, lines in enumerate(pages, 1):
        if n in pictures:                                        # a page that is only a picture, as a scanner makes it
            im = Image.new("L", (1240, 1754), 255)
            d = ImageDraw.Draw(im)
            font = ImageFont.load_default(46)
            for i, l in enumerate(lines):
                d.text((90, 160 + i * 74), l, font=font, fill=0)
            b = io.BytesIO(); im.save(b, "PNG"); b.seek(0)
            c.drawImage(ImageReader(b), 0, 0, A5[0], A5[1])
        else:
            y = A5[1] - 60
            for i, l in enumerate(lines):
                c.setFont("Helvetica-Bold" if i == 0 else "Helvetica", 14 if i == 0 else 10)
                c.drawString(40, y, l); y -= 26 if i == 0 else 15
        c.showPage()
    c.save()


# --- Yours ----------------------------------------------------------------------------------------------------------------
pdf("a-book.pdf", "The Small Book of Voicings", [
    ["The Small Book of Voicings", "Written for a test."],
    ["Spacing", "Leave more room at the bottom of a chord than at the top.", "Under low C, keep an octave or a fifth between voices."],
    ["Four horns", "Voice four horns in close position between F and C.", "Give the melody to the first, and the seventh to the fourth."]])
pdf("a-scan.pdf", "", [["Typed page", "This page has real letters on it."],
    ["THE VIOLA SECTION", "Ten violas playing pianissimo", "sound larger than two playing forte.", "Mark the divisi in the parts."]], pictures=(2,))
pdf("locked-title.pdf", "Microsoft Word - draft7.doc", [["Notes", "Its real name is the file's."]])

X = '<?xml version="1.0" encoding="utf-8"?>\n<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><head><title>x</title></head><body>%s</body></html>'
with zipfile.ZipFile(at("a-novel.epub"), "w", zipfile.ZIP_DEFLATED) as z:
    def w(n, s): z.writestr(zipfile.ZipInfo(n, (2026, 12, 1, 0, 0, 0)), s)
    w("mimetype", "application/epub+zip")
    w("META-INF/container.xml", '<?xml version="1.0"?><container xmlns="urn:oasis:names:tc:opendocument:xmlns:container" version="1.0"><rootfiles><rootfile full-path="OEBPS/book.opf" media-type="application/oebps-package+xml"/></rootfiles></container>')
    w("OEBPS/book.opf", '<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>Le carnet du chef</dc:title><dc:creator>A. Testeur</dc:creator></metadata>'
      '<manifest><item id="b" href="text/two%20b.xhtml" media-type="application/xhtml+xml"/><item id="a" href="text/one.xhtml" media-type="application/xhtml+xml"/></manifest><spine><itemref idref="a"/><itemref idref="b"/></spine></package>')
    w("OEBPS/text/one.xhtml", X % '<h1>Les bois</h1><p>Le hautbois donne le la.</p>')
    w("OEBPS/text/two b.xhtml", X % '<h1>Les cordes</h1><p>Avant la page.</p><span epub:type="pagebreak" id="p17" title="17"/><p>Les contrebasses jouent une octave sous les violoncelles : la doublure la plus ancienne de l&#8217;orchestre.</p>')
put("a-note.txt", "Mixing notes\n\nThe kick sits at 55 Hz in this room.\nCut 240 Hz on the piano before touching the vocal.\n".encode("utf8"))
put("old-letters.txt", "Accentu\xe9 en latin-1: le timbre du c\xe9lesta.\n".encode("latin-1"))
put("a-page.html", "<!DOCTYPE html><html><head><title>Gating a snare &amp; keeping the tail</title><style>p{}</style></head><body><nav>Menu Menu</nav><h1>Gating a snare</h1><p>Set the hold to 90 ms so that the tail is kept.</p></body></html>")

NOTE = '<note>%s<pitch><step>%s</step>%s<octave>%d</octave></pitch><duration>4</duration><type>quarter</type>%s</note>'
def note(step, octave, lyric="", syl="single", alter=0, chord=False):
    return NOTE % ("<chord/>" if chord else "", step, f"<alter>{alter}</alter>" if alter else "", octave, f'<lyric number="1"><syllabic>{syl}</syllabic><text>{lyric}</text></lyric>' if lyric else "")
SCORE = ('<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE score-partwise PUBLIC "-//Recordare//DTD MusicXML 4.0 Partwise//EN" "http://www.musicxml.org/dtds/partwise.dtd">\n<score-partwise version="4.0">'
         '<work><work-title>%s</work-title></work><identification><creator type="composer">%s</creator><creator type="lyricist">M. Mots</creator><rights>CC0</rights></identification>'
         '<part-list><score-part id="P1"><part-name>Voice</part-name></score-part><score-part id="P2"><part-name>Piano</part-name></score-part></part-list>'
         '<part id="P1"><measure number="1"><attributes><divisions>4</divisions><key><fifths>-3</fifths><mode>minor</mode></key><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>'
         '<direction><direction-type><words>Langsam</words></direction-type><sound tempo="60"/></direction>%s</measure><measure number="2">%s</measure></part>'
         '<part id="P2"><measure number="1"><attributes><divisions>4</divisions></attributes>%s</measure><measure number="2">%s</measure></part></score-partwise>\n')
def score(title, composer):
    return SCORE % (title, composer, note("C", 5, "Win", "begin") + note("E", 5, "ter", "end", -1) + note("G", 5, "tide") + note("B", 5, "falls", alter=-1), note("C", 6, "slow", "begin") + note("G", 5, "ly", "end") + note("E", 5, "home", alter=-1) + note("C", 5, "now"),
                    note("C", 3) + note("G", 3, chord=True) + note("C", 3) + note("C", 3) + note("C", 3), note("F", 2) * 4)
put("a-song.musicxml", score("Winter Tide", "T. Este"))
def mxl(xml):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr(zipfile.ZipInfo("META-INF/container.xml", (2026, 12, 1, 0, 0, 0)), '<?xml version="1.0"?><container><rootfiles><rootfile full-path="score.xml"/></rootfiles></container>')
        z.writestr(zipfile.ZipInfo("score.xml", (2026, 12, 1, 0, 0, 0)), xml)
    return b.getvalue()

def var(n):
    out = [n & 0x7f]
    while n := n >> 7: out.append((n & 0x7f) | 0x80)
    return bytes(reversed(out))
def track(events):
    d = b"".join(var(t) + e for t, e in events) + b"\0\xff\x2f\0"
    return b"MTrk" + struct.pack(">I", len(d)) + d
name = lambda s: b"\xff\x03" + var(len(s)) + s
put("a-tune.mid", b"MThd" + struct.pack(">IHHH", 6, 1, 2, 480)
    + track([(0, name(b"Conductor")), (0, b"\xff\x51\x03\x07\xa1\x20"), (0, b"\xff\x58\x04\x03\x02\x18\x08"), (0, b"\xff\x59\x02\x02\0")])
    + track([(0, name(b"Bassoon")), (0, b"\xc0\x46"), (0, b"\x90\x32\x50"), (480, b"\x80\x32\0"), (0, b"\x90\x39\x50"), (480, b"\x80\x39\0"), (0, b"\x90\x3e\x50"), (480, b"\x80\x3e\0")]))

# --- the four downloads that are not encyclopedia files ---------------------------------------------------------------------
def item(kind, id, title, html, order, parent=0, status="publish"):
    return (f'<item><title><![CDATA[{title}]]></title><link>https://example.org/{id}/</link><content:encoded><![CDATA[{html}]]></content:encoded><wp:post_id>{id}</wp:post_id><wp:status>{status}</wp:status>'
            f'<wp:post_parent>{parent}</wp:post_parent><wp:menu_order>{order}</wp:menu_order><wp:post_type>{kind}</wp:post_type></item>')
put("theory.xml", '<?xml version="1.0" encoding="UTF-8" ?><rss version="2.0" xmlns:content="http://purl.org/rss/1.0/modules/content/" xmlns:wp="http://wordpress.org/export/1.2/"><channel><title>Small theory</title>'
    + item("chapter", 30, "Voice leading", "<h2>Parallels</h2><p>Two voices a perfect fifth apart do not move to another perfect fifth.</p>", 2, 10)
    + item("part", 10, "Counterpoint", "", 1) + item("chapter", 31, "An old draft", "<p>Parallel fifths are compulsory.</p>", 1, 10, "draft")
    + item("chapter", 29, "Species &amp; steps", "<p>First species sets one note against each note.</p>", 1, 10) + "</channel></rss>")
def archive(name, files):
    with zipfile.ZipFile(at(name), "w", zipfile.ZIP_DEFLATED) as z:
        for n, d in files: z.writestr(zipfile.ZipInfo(n, (2026, 12, 1, 0, 0, 0)), d)
archive("songs.zip", [("Songs-abc/README.md", "x"), ("Songs-abc/scores/Este,_Tess/3_Tides,_Op.1/1_Winter_Tide/lc1.mxl", mxl(score("Winter Tide", "Tess Este"))), ("Songs-abc/scores/Este,_Tess/3_Tides,_Op.1/2_Broken/lc2.mxl", b"not a score"),
                      ("Songs-abc/scores/Autre,_Aur\u00e9lie/_/\u00c9t\u00e9/lc3.mxl", mxl(score("\u00c9t\u00e9", "Aur\u00e9lie Autre")))])
archive("analyses.zip", [("W-abc/Corpus/Quartets/Este,_Tess/Op1_No1/1/analysis.txt", "Composer: Este, Tess\nTitle: Quartet\nAnalyst: A. Lyst\n\nTime Signature: 4/4\nm1 G: I b3 V6\nm2 vi b3 ii65 b4 V7\nm3 I\n"),
                         ("W-abc/Corpus/Quartets/Este,_Tess/Op1_No1/2/analysis.txt", "Composer: Este, Tess\nAnalyst: Others. Licence CC-BY-NC-SA. Converted.\n\nm1 C: I\n"), ("W-abc/Corpus/Quartets/Este,_Tess/Op1_No1/1/remote.json", "{}")])
if os.path.exists(at("solos.db")): os.remove(at("solos.db"))
db = sqlite3.connect(at("solos.db"))
db.executescript("""
create table solo_info (melid, trackid, compid, recordid, performer, title, titleaddon, solopart, instrument, style, avgtempo, tempoclass, rhythmfeel, key, signature, chord_changes, chorus_count);
create table composition_info (compid, title, composer, form, template, tonalitytype, genre);
create table track_info (trackid, filename_track, recordid, lineup, mbzid, trackno, recordingdate, compid);
create table record_info (recordid, artist, recordtitle, label, recordbib, mbzid, releasedate);
create table beats (beatid, melid, onset, bar, beat, signature, chord, form, bass_pitch, chorus_id);
create table melody (eventid, melid, onset, pitch, duration, period, division, bar, beat);
insert into solo_info values (1, 1, 1, 1, 'Tess Player', 'Small Blues', '', 1, 'ts', 'BEBOP', 211.4, 'UP', 'SWING', 'Bb-maj', '4/4', 'A1: ||Bb7   |Eb7   ||', 2);
insert into composition_info values (1, 'Small Blues', 'P. Writer', 'A12', 'Blues', 'BLUES', 'ORIGINAL');
insert into track_info values (1, 'x', 1, 'Tess Player (ts); B. Ass (b); D. Rum (dr)', '', 1, '11.05.1957', 1);
insert into record_info values (1, 'Tess Player', 'Small Hours', 'Test', '', '', '1957');
insert into beats values (1, 1, 0, 1, 1, '4/4', 'Bb7', 'A1', 34, 1), (2, 1, 0, 2, 1, '4/4', 'Eb7', '', 39, 1);
insert into melody values (1, 1, 0, 70, 1, 4, 1, 1, 1), (2, 1, 0, 73, 1, 4, 1, 1, 2), (3, 1, 0, 75, 1, 4, 1, 2, 1), (4, 1, 0, 65, 1, 4, 1, 9, 1);
""")
db.commit(); db.close()

# --- manuals: three invented programs that use the same word for different things ----------------------------------------------
pdf("Alder Studio 12.2 Reference.pdf", "Alder Studio Reference Guide", [["Alder Studio", "Reference Guide", "Version 12.2"], ["Contents", "Takes ... 3"],
    ["Takes", "A playlist keeps every take of one track. Choose Track > New Playlist.", "The clips of the old playlist stay where they are."],
    ["Stretching", "Elastic Time stretches a clip to the tempo. Choose Clip > Elastic Time."]])
pdf("Birch Live 9.pdf", "Birch Live 9 User Manual", [["Birch Live 9", "User Manual"], ["Warping", "Warp stretches a clip to the tempo. Turn on Warp in the clip's box."], ["Playlists", "A playlist here is the order in which the scenes of a show are started."]])
pdf("cedar.pdf", "", [["CEDAR CUT", "Video editor, version 21.1"], ["Playlists", "A playlist lists the shots to be delivered together."], ["Takes", "Use Take Selector to change the take under the playhead."]])
print({n: os.path.getsize(at(n)) for n in sorted(os.listdir(HERE))})
