#!/usr/bin/env python3
"""Puts searches to the library's own reader, one after another and as long as each takes, and writes down for each: the seconds,
how many times the reader went to the file and for how many bytes, how often it had to jump, and the pages it gave. With the files mounted over the web the
seconds are the line's; the jumps are the reader's own, and on a turning drive each is a wait of some twelve milliseconds.

  read_online.py READER FOLDER SEARCHES     a search a line: "en|words" or "fr|words"; strace is used when it is there"""
import json, os, re, shutil, signal, socket, subprocess, sys, tempfile, time
from urllib.parse import quote

reader, folder, searches = sys.argv[1:4]
files = {lang: next((f for f in sorted(os.listdir(folder), reverse=True) if f.startswith("wikipedia_%s_all_nopic" % lang) and f.endswith(".zim")), None) for lang in ("en", "fr")}
room = tempfile.mkdtemp(prefix="tkl")
host, trace = os.path.join(room, "s.sock"), os.path.join(room, "trace.txt")
command = [reader, "--host", host, "--parent-pid", str(os.getpid()), "--shelves", folder]
if shutil.which("strace"): command = ["strace", "-f", "-qq", "-e", "trace=pread64", "-o", trace] + [c if c != str(os.getpid()) else "PARENT" for c in command]
if command[0] == "strace":
    i = command.index("--parent-pid"); del command[i:i + 2]          # its parent is strace now
run = subprocess.Popen(command, stderr=subprocess.DEVNULL, start_new_session=True)
for _ in range(200):
    if os.path.exists(host) or run.poll() is not None: break
    time.sleep(0.05)
if not os.path.exists(host): sys.exit("the reader did not start")


def ask(path, limit=1500):
    s = socket.socket(socket.AF_UNIX); s.settimeout(limit); s.connect(host)
    s.sendall(("GET %s HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n" % path).encode())
    got = b""
    while True:
        part = s.recv(1 << 16)
        if not part: break
        got += part
    head, _, body = got.partition(b"\r\n\r\n")
    if b"chunked" in head.lower():
        out = b""
        while body:
            size, _, body = body.partition(b"\r\n")
            n = int(size or b"0", 16)
            if n == 0: break
            out += body[:n]; body = body[n + 2:]
        body = out
    return json.loads(body.decode("utf-8", "replace"))


seen = [0]
def reads():
    """How many reads of the big files since the last time, and their bytes."""
    if not os.path.exists(trace): return 0, 0, 0
    with open(trace, errors="replace") as f:
        f.seek(seen[0]); text = f.read(); seen[0] = f.tell()
    got = [(int(f), int(at), int(n)) for f, at, n in re.findall(r"pread64\((\d+),.*?, (\d+)\)\s*= (\d+)$", text, re.M)]
    # what a turning disk waits for: a read that is not within 128 KB after the one before it, which the system has read ahead
    jumps, where = 0, {}
    for f, at, n in got:
        if not 0 <= at - where.get(f, -1 << 60) <= 131072: jumps += 1
        where[f] = at + n
    return len(got), sum(n for _, _, n in got), jumps


for lang, name in files.items():
    if name is None: print("no", lang, "file in", folder); continue
    began = time.time(); a = ask("/about?file=" + quote(name)); n, size, jumps = reads()
    print("%s opened in %.1f s: %d reads, %d jumps, %.1f MB; %s entries" % (name, time.time() - began, n, jumps, size / 1e6, a.get("entries")), flush=True)
for line in open(searches, encoding="utf-8"):
    lang, _, words = line.strip().partition("|")
    if lang not in files or files[lang] is None: continue
    began = time.time()
    a = ask("/look?file=%s&words=%s&pages=4&each=2" % (quote(files[lang]), quote(words)))
    n, size, jumps = reads()
    print("%s | %s: %.1f s, %d reads, %d jumps, %.1f MB%s" % (lang, words, time.time() - began, n, jumps, size / 1e6, "" if a.get("ok") else "; refused: " + str(a.get("why"))), flush=True)
    for f in a.get("found", []): print("     %s > %s: %s" % (f["title"], f["heading"], f["text"][:170].replace("\n", " ")), flush=True)
os.killpg(run.pid, signal.SIGKILL)
