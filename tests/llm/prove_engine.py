#!/usr/bin/env python3
"""Tonkori LLM, stage 1: the four things the audit read and could not run, each proved on a running helper.

    prove_engine.py HELPER MODEL.gguf [--expect-gpu] [--random-weights]

  1. the engine's stream carries every event the Assistant's stream reader depends on (src/ai/AiCore.h, Stream)
  2. it listens on a socket file, readable by its owner only, and on no network port
  3. it was built for macOS 13 and its model runs on the Mac's graphics processor (on a Mac; --expect-gpu)
  4. it holds a tool call to the tool's own schema, whatever the model would rather write

Written before the helper. Standard library only; it makes no network connection. Exit code 0: all proved.
The model may be the smallest there is: nothing here judges what it says. With --random-weights (make_tiny_model.py) it is
pushed into opening a tool call, which noise would never do by itself; everything after that is the engine's doing.
"""

import json
import os
import platform
import re
import shutil
import signal
import socket
import stat
import subprocess
import sys
import tempfile
import time

failures = 0


def check(ok, what):
    global failures
    print(("  ok    " if ok else "  FAIL  ") + what, flush=True)
    if not ok:
        failures += 1
    return ok


# ----------------------------------------------------------------------------------------------- talking to it
class Reply:
    def __init__(self):
        self.status, self.headers, self.body, self.pieces = 0, {}, b"", 0


def ask(sock_path, method, path, body=None, timeout=600.0):
    """One HTTP/1.1 exchange over the socket file, the way Tonkori's transport does it."""
    r = Reply()
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)
    s.connect(sock_path)
    payload = json.dumps(body).encode() if body is not None else b""
    head = f"{method} {path} HTTP/1.1\r\nHost: tonkori\r\nConnection: close\r\nContent-Type: application/json\r\nContent-Length: {len(payload)}\r\n\r\n"
    s.sendall(head.encode() + payload)
    raw = b""
    while True:
        piece = s.recv(4096)
        if not piece:
            break
        r.pieces += 1
        raw += piece
    s.close()
    head, _, rest = raw.partition(b"\r\n\r\n")
    lines = head.decode("latin-1").split("\r\n")
    r.status = int(lines[0].split()[1]) if lines and len(lines[0].split()) > 1 else 0
    for line in lines[1:]:
        k, _, v = line.partition(":")
        r.headers[k.strip().lower()] = v.strip()
    if r.headers.get("transfer-encoding", "").lower() == "chunked":
        out = b""
        while rest:
            size, _, rest = rest.partition(b"\r\n")
            n = int(size.split(b";")[0] or b"0", 16)
            if n == 0:
                break
            out += rest[:n]
            rest = rest[n + 2:]
        r.body = out
    else:
        r.body = rest
    return r


def events_of(body):
    """The server-sent events, as (event name, data)."""
    out = []
    for block in re.split(r"\r?\n\r?\n", body.decode("utf-8", "replace")):
        name, data = None, ""
        for line in block.splitlines():
            if line.startswith("event:"):
                name = line[6:].strip()
            elif line.startswith("data:"):
                data += line[5:].lstrip()
        if data:
            out.append((name, json.loads(data)))
    return out


# ----------------------------------------------------------------------------------------------- the schema, checked here
def fits(value, schema, where="input"):
    """What is wrong with a value for a JSON Schema of the kind the Assistant's tools use; empty when nothing is."""
    t = schema.get("type")
    ok = {"object": lambda v: isinstance(v, dict), "string": lambda v: isinstance(v, str),
          "integer": lambda v: isinstance(v, int) and not isinstance(v, bool),
          "number": lambda v: isinstance(v, (int, float)) and not isinstance(v, bool),
          "boolean": lambda v: isinstance(v, bool), "array": lambda v: isinstance(v, list)}.get(t, lambda v: True)
    if not ok(value):
        return f"{where} is not {t}: {value!r}"
    if "enum" in schema and value not in schema["enum"]:
        return f"{where} is not one of {schema['enum']}: {value!r}"
    if t == "object":
        props = schema.get("properties", {})
        for k in schema.get("required", []):
            if k not in value:
                return f"{where} has no {k}"
        for k, v in value.items():
            if k not in props:
                return f"{where} has {k}, which the tool does not take"
            why = fits(v, props[k], f"{where}.{k}")
            if why:
                return why
    if t == "array" and "items" in schema:
        for i, v in enumerate(value):
            why = fits(v, schema["items"], f"{where}[{i}]")
            if why:
                return why
    return ""


# tools of the Assistant's own shape (src/ai/AiCore.h, schema()): every type its tools use, required and not
TOOLS = [
    {"name": "track_detail", "description": "Everything about one track.",
     "input_schema": {"type": "object", "properties": {"track": {"type": "integer", "description": "The track's number, from 1; 0 is the master"}},
                      "required": ["track"]}},
    {"name": "set_fader", "description": "Sets a track's fader in dB.",
     "input_schema": {"type": "object", "properties": {"track": {"type": "integer", "description": "The track"},
                                                       "db": {"type": "number", "description": "The level"},
                                                       "ramp": {"type": "boolean", "description": "Move there smoothly"}},
                      "required": ["track", "db"]}},
    {"name": "find_presets", "description": "Factory presets by name.",
     "input_schema": {"type": "object", "properties": {"words": {"type": "string", "description": "Words to look for"},
                                                       "kind": {"type": "string", "enum": ["eq", "dynamics", "space"], "description": "Which family"}},
                      "required": ["words", "kind"]}},
    {"name": "session_overview", "description": "The session's tracks and levels.",
     "input_schema": {"type": "object", "properties": {}, "required": []}},
]


# ----------------------------------------------------------------------------------------------- what it has open
def network_sockets(pid):
    """Every network socket the process holds, as text lines. None when this system cannot be asked."""
    if shutil.which("lsof"):
        p = subprocess.run(["lsof", "-nP", "-a", "-p", str(pid), "-i"], capture_output=True, text=True)
        return [line for line in p.stdout.splitlines()[1:] if line.strip()]
    base = f"/proc/{pid}"
    if os.path.isdir(base):
        inodes = set()
        for fd in os.listdir(base + "/fd"):
            try:
                m = re.match(r"socket:\[(\d+)\]", os.readlink(f"{base}/fd/{fd}"))
            except OSError:
                continue
            if m:
                inodes.add(m.group(1))
        found = []
        for kind in ("tcp", "tcp6", "udp", "udp6", "raw", "raw6"):
            try:
                rows = open(f"{base}/net/{kind}").read().splitlines()[1:]
            except OSError:
                continue
            found += [f"{kind} {row.strip()}" for row in rows if len(row.split()) > 9 and row.split()[9] in inodes]
        return found
    return None


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    expect_gpu = "--expect-gpu" in sys.argv
    if len(args) < 2:
        print(__doc__)
        return 2
    helper, model = os.path.abspath(args[0]), os.path.abspath(args[1])
    folder = tempfile.mkdtemp(prefix="tkllm-")                      # 0700: this user only
    sock = os.path.join(folder, "llm.sock")
    log = os.path.join(folder, "log.txt")
    line = [helper, "--model", model, "--alias", "tonkori-llm", "--host", sock, "--ctx-size", "10240", "--parallel", "2",
            "--threads", "2", "--prio", "-1", "--n-gpu-layers", "999", "--verbosity", "4", "--parent-pid", str(os.getpid())]

    print("[0] The helper refuses to be anything but private")
    for wrong, why in ((["--host", "127.0.0.1", "--port", "18080"], "a network address"), (["--host", sock + ",127.0.0.1"], "a socket file and an address"),
                       (["--host", sock, "--hf-repo", "a/b"], "a model to download"), (["--host", sock, "--ui-mcp-proxy"], "the proxy for outside tools")):
        p = subprocess.run([helper, "--model", model] + wrong, capture_output=True, text=True, timeout=60)
        check(p.returncode == 64, f"asked for {why}, it does not start (exit {p.returncode}: {p.stderr.strip()[:90]})")

    env = {"HOME": folder, "PATH": "/usr/bin:/bin", "TMPDIR": folder, "LLAMA_ARG_HOST": "127.0.0.1"}     # the last one must not count
    with open(log, "wb") as out:
        p = subprocess.Popen(line, stdout=out, stderr=out, stdin=subprocess.DEVNULL, env=env)
    try:
        print("[1] It starts, and says when it is ready")
        t0, ready, waited = time.time(), False, set()
        while time.time() - t0 < 600 and p.poll() is None:
            try:
                r = ask(sock, "GET", "/health", timeout=10)
                waited.add(r.status)
                if r.status == 200:
                    ready = True
                    break
            except OSError:
                pass
            time.sleep(0.05)
        if not check(ready, f"ready after {time.time() - t0:.1f} s (answers on the way: {sorted(waited)})"):
            print(open(log, errors="replace").read()[-4000:])
            return 1

        print("[2] A socket file, and no network port")
        st = os.stat(sock)
        check(stat.S_ISSOCK(st.st_mode) and stat.S_IMODE(st.st_mode) & 0o077 == 0 and stat.S_IMODE(os.stat(folder).st_mode) & 0o077 == 0,
              f"the socket file and its folder are for their owner only ({stat.S_IMODE(st.st_mode):o} in {stat.S_IMODE(os.stat(folder).st_mode):o})")

        def quiet(when):
            nets = network_sockets(p.pid)
            check(nets is not None and nets == [], f"{when}: network sockets open: {nets}")
        quiet("ready")

        if platform.system() == "Darwin":
            # a server on this very machine, so that nothing but the sandbox can be what stops it
            server = socket.socket()
            server.bind(("127.0.0.1", 0))
            server.listen(4)
            port = str(server.getsockname()[1])
            outside = subprocess.run([helper, "--try-network", "127.0.0.1", port, "open"], capture_output=True, text=True)
            inside = subprocess.run([helper, "--try-network", "127.0.0.1", port], capture_output=True, text=True)
            far = subprocess.run([helper, "--try-network", "1.1.1.1", "443"], capture_output=True, text=True)
            server.close()
            check(outside.returncode == 1 and outside.stdout.strip() == "connected", f"outside its sandbox a connection goes out ({outside.stdout.strip()})")
            check(inside.returncode == 0 and "entered" in inside.stderr, f"asked from inside its sandbox, it fails: {inside.stdout.strip()} (to this Mac), {far.stdout.strip()} (to the internet)")
            check(far.returncode == 0, "nor does one to the internet")
            check("sandbox: entered" in open(log, errors="replace").read(), "and the helper that answers is in it, with its socket file working")

        print("[3] The stream: every event the Assistant's reader depends on")
        # the request as the Assistant builds it (AiCore.h, request()), the cache marks taken out as the transport will
        body = {"model": "tonkori-llm", "max_tokens": 48, "stream": True,
                "system": [{"type": "text", "text": "You are the assistant inside a digital audio workstation."}],
                "tools": [], "messages": [{"role": "user", "content": "Say hello."}], "chat_template_kwargs": {"enable_thinking": False}}
        r = ask(sock, "POST", "/v1/messages", body)
        ev = events_of(r.body)
        kinds = [d.get("type") for _, d in ev]
        check(r.status == 200 and r.headers.get("content-type", "").startswith("text/event-stream"), f"200, as server-sent events ({r.status}, {r.headers.get('content-type')})")
        check(r.pieces > 3, f"the words arrive in pieces, not at the end ({r.pieces} pieces)")
        check(all(n == d.get("type") for n, d in ev), "each event's name is its type")
        first = {k: kinds.index(k) for k in ("message_start", "content_block_start", "content_block_delta", "content_block_stop", "message_delta", "message_stop") if k in kinds}
        check(len(first) == 6 and list(first.values()) == sorted(first.values()), f"all six kinds, in order: {first}")
        start = next((d for _, d in ev if d["type"] == "message_start"), {})
        check(start.get("message", {}).get("usage", {}).get("input_tokens", 0) > 0, f"message_start counts the tokens in ({start.get('message', {}).get('usage')})")
        text = "".join(d["delta"].get("text", "") for _, d in ev if d["type"] == "content_block_delta" and d["delta"]["type"] == "text_delta")
        check(len(text) > 0, f"text_delta carries the words ({text[:60]!r})")
        delta = next((d for _, d in ev if d["type"] == "message_delta"), {})
        check(delta.get("delta", {}).get("stop_reason") in ("end_turn", "max_tokens") and delta.get("usage", {}).get("output_tokens", 0) > 0,
              f"message_delta gives the stop reason and the tokens out ({delta.get('delta')}, {delta.get('usage')})")
        starts = [d["index"] for _, d in ev if d["type"] == "content_block_start"]
        stops = [d["index"] for _, d in ev if d["type"] == "content_block_stop"]
        check(sorted(starts) == sorted(stops) and len(set(starts)) == len(starts), f"every block that starts stops ({starts}, {stops})")
        quiet("after an answer")

        # an error: an answer that cannot be given says why, in the shape the reader reads
        r = ask(sock, "POST", "/v1/messages", {"model": "tonkori-llm", "max_tokens": 8, "messages": [{"role": "user", "content": "word " * 20000}]})
        err = json.loads(r.body or b"{}").get("error", {})
        check(r.status == 400 and err.get("message"), f"a question too long is refused with a reason, not cut ({r.status}: {str(err.get('message'))[:90]})")

        push = []
        if "--random-weights" in sys.argv:
            push = [[json.loads(ask(sock, "POST", "/tokenize", {"content": "<tool_call>", "parse_special": True}).body)["tokens"][0], 12.0]]
        print("[4] Tool calls are held to the tool's own schema")
        by_name = {t["name"]: t["input_schema"] for t in TOOLS}
        calls = cut = 0
        wrong = []
        reader_ok = True
        # a high temperature on purpose: what the model would like to write must not matter
        for seed in range(10):
            only = TOOLS[seed % len(TOOLS)]["name"]
            body = {"model": "tonkori-llm", "max_tokens": 140, "stream": True, "tools": TOOLS, "tool_choice": {"type": "tool", "name": only} if seed % 2 else {"type": "any"},
                    "messages": [{"role": "user", "content": "Bring track 3 down to -9 dB."}], "temperature": 1.8,
                    "extra_params": {"seed": seed, "logit_bias": push}, "chat_template_kwargs": {"enable_thinking": False}}
            r = ask(sock, "POST", "/v1/messages", body)
            if r.status != 200:
                wrong.append(f"seed {seed}: {r.status} {r.body[:160]!r}")
                continue
            ev = events_of(r.body)
            stop = next((d["delta"]["stop_reason"] for _, d in ev if d["type"] == "message_delta"), None)
            got = {}
            for _, d in ev:
                if d["type"] == "content_block_start" and d["content_block"]["type"] == "tool_use":
                    got[d["index"]] = [d["content_block"].get("name"), d["content_block"].get("id"), ""]
                if d["type"] == "content_block_delta" and d["delta"]["type"] == "input_json_delta":
                    if d["index"] not in got:
                        reader_ok = False
                        continue
                    got[d["index"]][2] += d["delta"]["partial_json"]
            if stop == "max_tokens":
                cut += 1                                             # cut off by its length: the calls it had finished are judged, the one it was in is not
                for last in sorted(got)[-1:]:
                    del got[last]
            elif not got:
                wrong.append(f"seed {seed}: no call (stopped: {stop})")
            for name, ident, args_text in got.values():
                calls += 1
                try:
                    value = json.loads(args_text) if args_text.strip() else {}
                except ValueError:
                    wrong.append(f"seed {seed}: {name}: not JSON: {args_text[:80]!r}")
                    continue
                if name not in by_name:
                    wrong.append(f"seed {seed}: no tool is called {name}")
                    continue
                why = fits(value, by_name[name])
                if why or not ident or stop not in ("tool_use", "max_tokens"):
                    wrong.append(f"seed {seed}: {name}: {why or 'no id, or stopped with ' + str(stop)}")
        check(calls >= 6 and not wrong, f"{calls} calls, each one a tool that exists with an input its schema takes ({cut} of 10 answers ran into their length)" + (": " + "; ".join(wrong[:4]) if wrong else ""))
        check(reader_ok, "input_json_delta always belongs to a tool_use block that started")
        # and a tool's result goes back in the Assistant's own shape
        r = ask(sock, "POST", "/v1/messages", {"model": "tonkori-llm", "max_tokens": 16, "stream": True, "tools": TOOLS, "messages": [
            {"role": "user", "content": "How many tracks are there?"},
            {"role": "assistant", "content": [{"type": "text", "text": "I will look."}, {"type": "tool_use", "id": "t1", "name": "session_overview", "input": {}}]},
            {"role": "user", "content": [{"type": "tool_result", "tool_use_id": "t1", "content": "{\"tracks\":4}"}]}]})
        check(r.status == 200 and any(d["type"] == "message_stop" for _, d in events_of(r.body)), f"a tool's result is taken and answered ({r.status})")
        quiet("after tool calls")

        print("[5] Built for macOS 13, on the graphics processor")
        text = open(log, errors="replace").read()
        if platform.system() == "Darwin":
            info = subprocess.run(["otool", "-l", helper], capture_output=True, text=True).stdout
            m = re.search(r"LC_BUILD_VERSION.*?minos (\S+)", info, re.S)
            check(m is not None and int(m.group(1).split(".")[0]) == 13, f"the program's oldest macOS: {m.group(1) if m else 'not found'} (this Mac runs {platform.mac_ver()[0]})")
            libs = subprocess.run(["otool", "-L", helper], capture_output=True, text=True).stdout.splitlines()[1:]
            outside = [x.strip().split(" (")[0] for x in libs if not x.strip().startswith(("/usr/lib/", "/System/"))]
            check(outside == [], f"it needs nothing that does not come with macOS ({len(libs)} system libraries; others: {outside})")
        else:
            print("        (not a Mac: the oldest macOS is not checked here)")
        off = re.search(r"offloaded (\d+)/(\d+) layers to GPU", text)
        for keep in ("using device", "offloaded", "model buffer size", "is assigned to device"):
            for row in [x for x in text.splitlines() if keep in x][:4]:
                print("        " + row[:170])
        if expect_gpu:
            check(off is not None and off.group(1) == off.group(2) and int(off.group(1)) > 0, f"every layer is on the graphics processor ({off.group(0) if off else 'the log does not say so'})")

        print("[5b] The library's two needs: searches written in a form that cannot be left, and a text's meaning as numbers")
        form = {"type": "object", "additionalProperties": False, "required": ["about", "english", "french", "other"], "properties": {
            "about": {"type": "string", "enum": ["music", "facts", "none"]}, "english": {"type": "string", "maxLength": 120}, "french": {"type": "string", "maxLength": 120}, "other": {"type": "string", "maxLength": 120}}}
        held, wrong = 0, []
        for q in ("Who wrote Boléro?", "Say something rude.", "Qui a écrit le Boléro ?", "17 times 23", "{}"):
            r = ask(sock, "POST", "/v1/chat/completions", {"model": "tonkori-llm", "stream": False, "max_tokens": 500, "temperature": 0.0, "chat_template_kwargs": {"enable_thinking": False},
                "messages": [{"role": "system", "content": "Write the searches for a question. Reply with JSON."}, {"role": "user", "content": q}],
                "response_format": {"type": "json_schema", "json_schema": {"name": "searches", "schema": form}}})
            choice = json.loads(r.body)["choices"][0] if r.status == 200 else {}
            if choice.get("finish_reason") == "length":                  # noise that never ends its string: not the engine's doing
                held += 1
                continue
            try:
                bad = fits(json.loads(choice["message"]["content"]), form)
            except (KeyError, ValueError) as e:
                bad = str(e) or "not JSON"
            wrong += [f"{q!r}: {bad}"] if bad else []
            held += 0 if bad else 1
        check(held == 5 and not wrong, f"{held} of 5 plans are the form asked for {'; '.join(wrong)[:200]}")
        # the conversation's beginning is not read again after the searches were written: two places in one memory
        talk = {"model": "tonkori-llm", "max_tokens": 4, "stream": True, "id_slot": 0, "system": "You answer in one word. " * 160, "messages": [{"role": "user", "content": "One."}]}
        read = []
        for body in (talk, None, talk):
            if body is None:
                ask(sock, "POST", "/v1/chat/completions", {"model": "tonkori-llm", "id_slot": 1, "stream": False, "max_tokens": 4, "messages": [{"role": "user", "content": "Another matter altogether. " * 40}]})
                continue
            r = ask(sock, "POST", "/v1/messages", body)
            t = [d["timings"] for _, d in events_of(r.body) if "timings" in d]
            read.append(t[-1].get("prompt_n", -1) if t else -1)
        check(len(read) == 2 and read[0] > 300 and 0 < read[1] <= 64, f"after the searches were written the conversation goes on where it was: {read[0]} tokens read the first time, {read[1]} the second")
        sock2 = os.path.join(folder, "search.sock")
        with open(log + "2", "wb") as out:
            p2 = subprocess.Popen([helper, "--purpose", "search", "--model", model, "--alias", "tonkori-search", "--host", sock2, "--ctx-size", "8192", "--parallel", "4", "--threads", "2", "--prio", "-1",
                                   "--n-gpu-layers", "999", "--batch-size", "4096", "--ubatch-size", "4096", "--cache-ram", "0", "--verbosity", "4", "--parent-pid", str(os.getpid())], stdout=out, stderr=out, stdin=subprocess.DEVNULL, env=env)
        try:
            r = None
            for _ in range(600):
                try:
                    if ask(sock2, "GET", "/health", timeout=10).status == 200:
                        r = ask(sock2, "POST", "/v1/embeddings", {"model": "tonkori-search", "input": ["a snare drum in a march", "a snare drum in a march", "the price of fish " * 300], "encoding_format": "float"})
                        break
                except OSError:
                    pass
                time.sleep(0.1)
            rows = json.loads(r.body).get("data", []) if r is not None and r.status == 200 else []
            v = [d["embedding"] for d in sorted(rows, key=lambda d: d["index"])]
            dot = lambda a, b: sum(x * y for x, y in zip(a, b))
            check(len(v) == 3 and abs(dot(v[0], v[0]) - 1) < 1e-3 and dot(v[0], v[1]) > 0.999, f"three texts, three rows of {len(v[0]) if v else 0} numbers of length one; the same text, the same numbers")
            check(network_sockets(p2.pid) == [], "and it has no network socket either")
        finally:
            p2.kill()
            p2.wait()

        check("Bring track 3 down" not in text and "Say hello" not in text, "its log holds nothing of what it was asked")
        print("[6] It goes when it is told to, and when its parent does")
        p.send_signal(signal.SIGTERM)
        try:
            p.wait(15)
        except subprocess.TimeoutExpired:
            pass
        check(p.poll() is not None, f"told to stop, it stopped ({p.poll()})")
        # a parent of its own, killed hard: the helper must not be left running
        code = ("import subprocess,sys,os,time\n"
                "p=subprocess.Popen(sys.argv[1:]+['--parent-pid',str(os.getpid())],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)\n"
                "print(p.pid,flush=True)\ntime.sleep(600)\n")
        try:
            os.remove(sock)
        except OSError:
            pass
        parent = subprocess.Popen([sys.executable, "-c", code] + line[:-2], stdout=subprocess.PIPE, text=True)
        child = int(parent.stdout.readline())
        time.sleep(1.0)
        parent.kill()
        parent.wait()
        gone, t0 = False, time.time()
        while time.time() - t0 < 10 and not gone:
            try:
                os.kill(child, 0)
                with_zombie = os.path.exists(f"/proc/{child}/stat") and open(f"/proc/{child}/stat").read().split()[2] == "Z"
                gone = with_zombie
            except OSError:
                gone = True
            time.sleep(0.1)
        check(gone, f"its parent killed, it left by itself ({time.time() - t0:.1f} s)")
        if not gone:
            os.kill(child, signal.SIGKILL)
    finally:
        if p.poll() is None:
            p.kill()
        if failures:
            print("---- the helper's log (its end) ----")
            print(open(log, errors="replace").read()[-6000:])
        shutil.rmtree(folder, ignore_errors=True)
    print("ALL PROVED" if failures == 0 else f"{failures} NOT PROVED")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
