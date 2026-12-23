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
