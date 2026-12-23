#!/usr/bin/env python3
"""The answer key of the exam's general questions (world.json), checked against the pages it names: each page exists, says what
the key says it does ("says"), and holds the answer. Run by .github/workflows/llm-library-proof.yml ([key]) when the questions
change. A question about a program names its manual, which is not fetched here: the app itself looks the answer up in the owner's copy
before it asks (src/llm/exam/Sitting.cpp), and leaves out a question whose answer is not in it."""
import json, os, re, sys, time, unicodedata, urllib.parse, urllib.request
HERE = os.path.dirname(os.path.abspath(__file__))
plain = lambda s: re.sub(r"\s+", " ", "".join(c for c in unicodedata.normalize("NFKD", s.replace("♭", "-flat").replace("♯", "-sharp").replace("’", "'").replace("–", "-").replace("\xa0", " ")) if not unicodedata.combining(c)).lower())


def page(title, lang):
    u = f"https://{lang}.wikipedia.org/w/api.php?" + urllib.parse.urlencode({"action": "query", "prop": "extracts|info", "explaintext": 1, "redirects": 1, "format": "json", "titles": title})
    for wait in (0, 5, 20):
        time.sleep(wait)
        try:
            with urllib.request.urlopen(urllib.request.Request(u, headers={"User-Agent": "Tonkori-DAW-exam-key/1 (https://github.com/maamo-maker/tonkori-daw)"}), timeout=60) as r:
                p = next(iter(json.load(r)["query"]["pages"].values()))
                if "extract" not in p:                        # no page of that name: those it could be, for whoever puts it right
                    f = f"https://{lang}.wikipedia.org/w/api.php?" + urllib.parse.urlencode({"action": "query", "list": "search", "srsearch": title, "srlimit": 6, "format": "json"})
                    with urllib.request.urlopen(urllib.request.Request(f, headers={"User-Agent": "Tonkori-DAW-exam-key/1 (https://github.com/maamo-maker/tonkori-daw)"}), timeout=60) as g:
                        return "no such page; could be: " + " | ".join(x["title"] for x in json.load(g)["query"]["search"]), ""
                return p.get("title", ""), p.get("extract", "") or ""
        except Exception as e:
            last = e
    return "", f"({last})"


bad = 0
for q in json.load(open(os.path.join(HERE, "world.json")))["questions"]:
    s = q["source"]
    if q.get("none") or "page" not in s:
        continue
    title, text = page(s["page"], s["lang"])
    body = plain(title + "\n" + text)
    says = [w for w in s.get("says", []) if plain(w) in body]
    answers = [a if isinstance(a, str) else " ".join(a) for a in q["accept"]]
    # worked out from the page and not written on it (a set of notes, half a sample rate, one of four tempos): what the page says is enough
    held = q.get("form") == "notes" or s.get("workedOut") or q.get("others") or any(plain(a) in body for a in answers)
    ok = len(text) > 200 and (says or not s.get("says")) and held
    bad += not ok
    print(("ok    " if ok else "LOOK  ") + f"{q['id']} [{title or s['page']}] {len(text)} letters; says {says}; answer {'there' if held else 'NOT there'}: {q['ask']}", flush=True)
    time.sleep(0.3)
print("ALL THERE" if bad == 0 else f"{bad} TO LOOK AT")
sys.exit(0 if bad == 0 else 1)
