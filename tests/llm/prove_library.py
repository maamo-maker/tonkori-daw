#!/usr/bin/env python3
"""Tonkori LLM, the library: the three things it stands on, proved before anything is built on them.

  1. The reader finds words in an encyclopedia file with the index that the file itself carries.
  2. The shelves' sizes and licences are what docs/PLAN-TONKORI-LLM.md, section 5, says.
  3. Each publisher gives a SHA-256 for its newest edition, and where.

  prove_library.py --small            against a small file of the same kind, made here, and a stand-in publisher
  prove_library.py --others           the shelves that are not files of that kind: what their publishers give
  prove_library.py --real [--mount D] against the publishers' own files. The big ones are not downloaded: D is where they
                                      are mounted over the web, read-only, so the reader reads the real file in place.

Needs the reader's Python binding (pip install libzim), for this proof only: the app has a reader of its own.
"""
import argparse, hashlib, html, http.server, json, os, re, sys, tempfile, threading, time, urllib.error, urllib.parse, urllib.request

from libzim.reader import Archive
from libzim.search import Query, Searcher
from libzim.writer import Creator, Hint, Item, StringProvider

AGENT = {"User-Agent": "TonkoriDAW-library-proof (https://github.com/maamo-maker/tonkori-daw)"}
failures, notes = [], []


def check(ok, what, seen=""):
    print(("  PASS  " if ok else "  FAIL  ") + what + (f" ({seen})" if seen != "" else ""), flush=True)
    if not ok:
        failures.append(what + (f" ({seen})" if seen != "" else ""))
    return ok


def note(what):
    print("        " + what, flush=True)
    notes.append(what)


# --- the publisher: a folder's listing, the newest edition of a series, its size and its SHA-256 -------------------------

def get(url, method="GET", limit=4_000_000, tries=3):
    for attempt in range(tries):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, method=method, headers=AGENT), timeout=60) as r:
                return r.status, dict((k.lower(), v) for k, v in r.headers.items()), r.read(limit), r.geturl()
        except urllib.error.HTTPError as e:
            return e.code, {}, b"", url
        except Exception as e:  # a slow mirror is tried again, and said
            why = e
            time.sleep(3)
    return 0, {}, str(why).encode(), url


def newest(folder, series):
    """The newest edition of a series in a publisher's listing: series_2026-11.zim, or series_2026-11a.zim."""
    status, _, body, _ = get(folder)
    names = set(re.findall(r'href="(?:\./)?(' + re.escape(series) + r'_(\d{4}-\d{2}[a-z]?)\.zim)"', html.unescape(body.decode("utf8", "replace"))))
    return (max(names, key=lambda n: n[1])[0] if names else None), sorted(n[0] for n in names), status


def sha_beside(url):
    """The SHA-256 a publisher puts beside its file: "<64 hex digits>  name"."""
    status, _, body, landed = get(url + ".sha256")
    found = re.match(r"\s*([0-9a-fA-F]{64})\b", body.decode("utf8", "replace"))
    return (found.group(1).lower() if status == 200 and found else None), status, landed


def size_of(url):
    status, headers, _, landed = get(url, "HEAD")
    return int(headers.get("content-length", 0)) if status == 200 else 0, landed


# --- the reader ----------------------------------------------------------------------------------------------------------

def plain(markup):
    markup = re.sub(r"(?is)<(script|style)\b.*?</\1>", " ", markup)
    return re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", markup))).strip()


def find(archive, words, count=8):
    began = time.time()
    search = Searcher(archive).search(Query().set_query(words))
    paths = [getattr(r, "path", r) for r in search.get_results(0, count)]
    return paths, search.get_estimated_matches(), time.time() - began


def page(archive, path):
    entry = archive.get_entry_by_path(path)
    item = entry.get_item()
    return entry.title, plain(bytes(item.content).decode("utf8", "replace")), item.mimetype


def facts(archive):
    out = {}
    for key in ("Title", "Name", "Date", "License", "Language", "Publisher", "Creator", "Source", "Flavour"):
        try:
            out[key] = bytes(archive.get_metadata(key)).decode("utf8", "replace")[:160]
        except Exception:
            out[key] = ""
    return out


class Page(Item):
    def __init__(self, path, title, body):
        super().__init__()
        self.path, self.title, self.body = path, title, body

    def get_path(self): return self.path
    def get_title(self): return self.title
    def get_mimetype(self): return "text/html"
    def get_contentprovider(self): return StringProvider(f"<html><head><title>{self.title}</title></head><body>{self.body}</body></html>")
    def get_hints(self): return {Hint.FRONT_ARTICLE: True}


def make_small(path, indexed=True):
    pages = [
        ("Harmon", "Harmon mute", "<p>The harmon mute is a hollow metal mute for the trumpet. Its stem may be removed.</p>"),
        ("Bolero", "Boléro", "<p>Boléro est une œuvre pour orchestre composée par Maurice Ravel en 1928. Le saxophone y chante.</p>"),
        ("Compressor", "Compressor", "<p>A compressor reduces the level of loud sounds above a threshold. Ratio, attack, release.</p>"),
        ("Ravel", "Maurice Ravel", "<p>Maurice Ravel (1875–1937) was a French composer. He wrote Daphnis et Chloé.</p>"),
    ]
    with Creator(path).config_indexing(indexed, "eng") as creator:
        creator.set_mainpath("Ravel")
        for entry in pages:
            creator.add_item(Page(*entry))
        for key, value in {"Title": "Small", "Name": "small", "Date": "2026-12-01", "License": "CC0", "Language": "eng",
                           "Creator": "Tonkori", "Publisher": "Tonkori", "Description": "A test"}.items():
            creator.add_metadata(key, value)


def prove_small():
    print("Against a small file of the same kind")
    with tempfile.TemporaryDirectory() as room:
        folder = os.path.join(room, "zim")
        os.makedirs(folder)
        old, new = "small_en_all_nopic_2026-08.zim", "small_en_all_nopic_2026-11.zim"
        make_small(os.path.join(folder, old))
        make_small(os.path.join(folder, new))
        make_small(os.path.join(room, "bare.zim"), indexed=False)
        a = Archive(os.path.join(folder, new))
        check(a.has_fulltext_index, "the file carries a word index")
        paths, _, _ = find(a, "stem removed trumpet")
        check(paths[:1] == ["Harmon"], "words are found with it", paths)
        for words in ("bolero ravel", "Boléro Ravel", "BOLÉRO", "daphnis chloe"):
            check(("Ravel" if "chloe" in words else "Bolero") in find(a, words)[0], f"accents and capitals or none, the same page: {words}")
        # what the app's own search has to make up for: the index keeps the ligature as it is written
        check("Bolero" in find(a, "œuvre")[0] and find(a, "oeuvre")[0] == [], "a ligature is found only as it is written, so both spellings are searched")
        title, text, kind = page(a, "Ravel")
        check("1875–1937" in text and "<" not in text, "a page comes back whole, as plain text", text[-60:])
        check(find(a, "zymurgy")[0] == [], "a word that is not there finds nothing")
        check(not Archive(os.path.join(room, "bare.zim")).has_fulltext_index, "a file without an index is seen to have none")
        damaged = os.path.join(room, "damaged.zim")
        with open(os.path.join(folder, new), "rb") as f, open(damaged, "wb") as g:
            g.write(f.read()[:2000])
        try:
            Archive(damaged)
            check(False, "half a file is refused")
        except Exception as e:
            check(True, "half a file is refused", type(e).__name__)

        digest = hashlib.sha256(open(os.path.join(folder, new), "rb").read()).hexdigest()
        with open(os.path.join(folder, new + ".sha256"), "w") as f:
            f.write(f"{digest}  {new}\n")

        class Quiet(http.server.SimpleHTTPRequestHandler):
            def __init__(self, *args): super().__init__(*args, directory=room)
            def log_message(self, *args): pass

        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Quiet)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        base = f"http://127.0.0.1:{server.server_port}/zim/"
        name, every, _ = newest(base, "small_en_all_nopic")
        check(name == new and len(every) == 2, "the newest edition is picked out of the publisher's listing", every)
        check(size_of(base + new)[0] == os.path.getsize(os.path.join(folder, new)), "its size, without downloading it")
        check(sha_beside(base + new)[0] == digest, "its SHA-256, beside it")
        check(sha_beside(base + old)[0] is None, "an edition without one is seen to have none")
        server.shutdown()


# --- the real files --------------------------------------------------------------------------------------------------------

KIWIX = "https://download.kiwix.org/zim/"
SHELVES = [  # series, folder, the plan's size, words -> a title or path that has to be among the first results
    ("wikipedia_en_all_nopic", "wikipedia/", 52.7e9, [("Ravel orchestration Boléro", "bol"), ("Duke Ellington orchestra Strayhorn", "ellington"),
                                                       ("harmon mute trumpet stem", "mute"), ("ondes Martenot Messiaen", "martenot")]),
    ("wikipedia_fr_all_nopic", "wikipedia/", 13e9, [("Nadia Boulanger élèves composition", "boulanger"), ("contrepoint fugue Bach", "contrepoint"),
                                                    ("musique acadienne", "acadi")]),
    ("gutenberg_en_lcc-m", "gutenberg/", 4e9, [("Rimsky-Korsakov principles of orchestration", "orchestration")]),
    ("music.stackexchange.com_en_all", "stack_exchange/", 329e6, [("parallel fifths voice leading", "")]),
    ("sound.stackexchange.com_en_all", "stack_exchange/", 73e6, [("footsteps foley recording", "")]),
    ("movies.stackexchange.com_en_all", "stack_exchange/", 276e6, [("aspect ratio film", "")]),
]


def prove_shelf(series, folder, planned, questions, mount):
    print(f"\n{series}")
    name, every, status = newest(KIWIX + folder, series)
    if not check(name is not None, "the publisher lists the series", f"HTTP {status}, {every}"):
        return
    url = KIWIX + folder + name
    size, landed = size_of(url)
    note(f"{name}: {size:,} bytes, from {urllib.parse.urlparse(landed).netloc}; every edition listed: {', '.join(every)}")
    check(0.75 * planned < size < 1.35 * planned, "its size is about what the plan says", f"{size / 1e9:.2f} GB, the plan {planned / 1e9:.2f} GB")
    digest, status, where = sha_beside(url)
    check(digest is not None, "the publisher gives its SHA-256", f"HTTP {status} at {where}: {digest}")

    local = None
    if size and size < 400e6:  # small enough to take whole, and to check that the SHA-256 is the file's
        local = os.path.join(tempfile.gettempdir(), name)
        summed = hashlib.sha256()
        with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=120) as r, open(local, "wb") as f:
            while block := r.read(1 << 20):
                summed.update(block)
                f.write(block)
        check(summed.hexdigest() == digest, "downloaded whole, that is the file's SHA-256")
    elif mount:
        local = os.path.join(mount, folder.strip("/"), name)
    if not local or not os.path.exists(local):
        note(f"not opened: {local}")
        failures.append(f"{series}: not opened")
        return
    began = time.time()
    archive = Archive(local)
    note(f"opened in {time.time() - began:.1f} s: {archive.article_count:,} articles, {archive.entry_count:,} entries")
    about = facts(archive)
    note(json.dumps(about, ensure_ascii=False))
    note("the licence, as the file states it: " + (about["License"] or "left blank; shelves.json has to say it, with where it was read"))
    check(archive.has_fulltext_index, "the file carries its own word index")
    for words, wanted in questions:
        try:
            paths, matches, took = find(archive, words)
            title, text, kind = page(archive, paths[0]) if paths else ("", "", "")
            check(bool(paths) and any(wanted in urllib.parse.unquote(p).lower() for p in paths), f"found: {words}",
                  f"{took:.1f} s over the web, about {matches:,}; {paths[:4]}")
            note(f"the first page, as text ({kind}, {len(text):,} characters): {text[:180]}")
        except Exception as e:
            check(False, f"found: {words}", repr(e))


def prove_others():
    print("\nThe shelves that are not files of that kind")
    for what in ("https://viva.pressbooks.pub/openmusictheory/", "https://jazzomat.hfm-weimar.de/download/download.html"):
        status, _, body, landed = get(what)
        text = body.decode("utf8", "replace")
        note(f"{what}: HTTP {status}, {len(text):,} characters")
        for link in sorted(set(re.findall(r'href="([^"]+(?:\.db|\.zip|\.epub|\.pdf|\.gz|\.sha256|\.md5|download\?type=[a-z_]+)[^"]*)"', text)))[:40]:
            whole = urllib.parse.urljoin(landed, html.unescape(link))
            size, at = size_of(whole)
            note(f"    {whole}: {size:,} bytes")
        for line in re.findall(r"(?i)[^<>\n]{0,80}(?:sha-?256|md5|checksum|open database license|odbl|cc by[^<>\n]{0,20}|creativecommons\.org/licenses/[a-z\-]+/[\d.]+)[^<>\n]{0,60}", text)[:10]:
            note("    says: " + line.strip()[:200])
    status, _, body, _ = get("https://viva.pressbooks.pub/openmusictheory/wp-json/pressbooks/v2/metadata")
    note(f"Open Music Theory, its own record: HTTP {status}: {body.decode('utf8', 'replace')[:900]}")
    for site in ("en", "fr"):  # the encyclopedias' files leave their licence blank: the encyclopedia itself says it
        status, _, body, _ = get(f"https://{site}.wikipedia.org/w/api.php?action=query&meta=siteinfo&siprop=rightsinfo&format=json")
        said = body.decode("utf8", "replace")
        check(status == 200 and "Attribution-Share" in said.replace("-Alike", "-Share") or "partage" in said.lower(), f"{site}.wikipedia.org states its licence", said[:220])
    token = os.environ.get("GH_TOKEN", "")
    for repo in ("OpenScore/Lieder", "OpenScore/StringQuartets", "MarkGotham/When-in-Rome"):
        for part in ("", "/commits?per_page=1", "/releases?per_page=2", "/license"):
            request = urllib.request.Request(f"https://api.github.com/repos/{repo}{part}", headers={**AGENT, **({"Authorization": f"Bearer {token}"} if token else {})})
            try:
                got = json.load(urllib.request.urlopen(request, timeout=60))
            except Exception as e:
                note(f"{repo}{part}: {e}")
                continue
            if part == "":
                note(f"{repo}: {got['size'] / 1024:.0f} MB with its history, licence {(got.get('license') or {}).get('spdx_id')}, changed {got['pushed_at']}")
            elif part.startswith("/commits"):
                note(f"    newest commit {got[0]['sha']} of {got[0]['commit']['committer']['date']}")
            elif part.startswith("/releases"):
                note("    releases: " + (json.dumps([{ 'tag': r['tag_name'], 'files': [(a['name'], a['size'], a.get('digest')) for a in r['assets']]} for r in got]) if got else "none"))
            else:
                note(f"    licence file: {got.get('path')}, {(got.get('license') or {}).get('name')}")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--small", action="store_true")
    p.add_argument("--real", action="store_true")
    p.add_argument("--others", action="store_true")
    p.add_argument("--mount")
    a = p.parse_args()
    if a.small or not (a.real or a.others):
        prove_small()
    if a.real:
        for shelf in SHELVES:
            try:
                prove_shelf(*shelf, a.mount)
            except Exception as e:
                check(False, shelf[0], repr(e))
    if a.others:
        prove_others()
    print("\nALL PROVED" if not failures else f"\n{len(failures)} NOT PROVED:\n  " + "\n  ".join(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
