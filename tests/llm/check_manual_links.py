#!/usr/bin/env python3
"""Tonkori LLM, the manuals: does each maker's page still answer, and where the open manuals' whole files are. A maker's manual is
never downloaded here: the page is asked for its first bytes only. Run by .github/workflows/llm-library-proof.yml when the table
(resources/llm/manuals.json) changes."""
import html, json, os, re, sys, urllib.error, urllib.parse, urllib.request
AGENT = {"User-Agent": "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15"}
rows = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../resources/llm/manuals.json")))["manuals"]


def ask(url, most=1500):
    try:
        with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=40) as r:
            return r.status, r.headers.get("Content-Type", ""), r.headers.get("Content-Length", ""), r.geturl(), r.read(most)
    except urllib.error.HTTPError as e:
        return e.code, "", "", url, b""
    except Exception as e:
        return 0, str(e)[:80], "", url, b""


for r in rows:
    if r["page"]:
        s, kind, size, at, _ = ask(r["page"])
        print(f"{'ok  ' if s == 200 else 'LOOK'} {s} {r['program']}: {kind.split(';')[0]} {size} {'-> ' + at if at != r['page'] else ''}", flush=True)
print("-- the open ones: whole files on their pages")
for name, page in (("Blender", "https://docs.blender.org/manual/en/latest/"), ("Kdenlive", "https://docs.kdenlive.org/en/"), ("Kdenlive", "https://docs.kdenlive.org/en/index.html"), ("Csound", "https://flossmanual.csound.com/"),
                   ("Audacity", "https://manual.audacityteam.org/"), ("Audacity", "https://manual.audacityteam.org/index.html"), ("Ardour", "https://manual.ardour.org/"), ("Ableton", "https://www.ableton.com/en/manual/welcome-to-live/"),
                   ("REAPER", "https://www.reaper.fm/userguide.php"), ("Samplitude", "https://borisfx.com/support/documentation/")):
    s, kind, size, at, body = ask(page, 3_000_000)
    text = body.decode("utf8", "replace")
    links = sorted({urllib.parse.urljoin(at, html.unescape(l)) for l in re.findall(r'href="([^"]+\.(?:pdf|epub|zip)(?:\?[^"]*)?)"', text)})
    print(f"{name} {s} {at}: {len(text)} characters; licence words: {sorted(set(re.findall(r'(?i)cc[- ]by[-a-z 0-9.]*|creative commons[^<.]{0,60}', text)))[:3]}")
    for l in links[:14]:
        s2, k2, n2, at2, _ = ask(l, 10)
        print(f"     {s2} {k2} {n2} {l}")

print("-- open manuals whose publisher gives a fingerprint")
for repo in ("csound-flossmanual/csound-floss", "audacity/manual", "audacity/audacity-manual", "audacity/audacity", "supercollider/supercollider", "pure-data/pure-data", "Ardour/manual", "blender/blender-manual"):
    s, _, _, _, body = ask(f"https://api.github.com/repos/{repo}/releases?per_page=3", 3_000_000)
    found = [(r["tag_name"], r["published_at"][:10], a["name"], a["size"], a.get("digest")) for r in (json.loads(body) if s == 200 else []) for a in r["assets"] if re.search(r"(?i)manual|floss|book|help|doc|pdf|epub", a["name"])]
    print(f"{repo}: {s} {found[:6]}")
for u in ("https://docs.kdenlive.org/en/epub/KdenliveManual.epub.sha256", "https://docs.blender.org/manual/en/latest/sha256sums.txt", "https://docs.blender.org/manual/en/5.0/blender_manual_epub.zip", "https://docs.blender.org/manual/en/4.5/blender_manual_epub.zip",
          "https://flossmanual.csound.com/build/csound-flossmanual-8.1.1.pdf", "https://flossmanual.csound.com/build/csound-flossmanual-8.1.1.epub", "https://www.shotcut.org/stockmedia/Shotcut%20User%20Guide.pdf"):
    s, k, n, at, _ = ask(u, 10)
    print(s, k, n, u)
