#!/usr/bin/env python3
"""AIS Radar's settings API (ais_web_host: components/ais_client/ais_web.c
and components/net_prov/net_ais.c, as the firmware builds them, on the
shim's store and HTTP server), asked as the configuration page asks it.
Open Waters' token goes in: 1023 characters whole, form-encoded or every
one %-escaped, blanks round a paste trimmed. One a character too long, or
with a character no token has, is refused and nothing is kept; a full
store answers 500 with nothing saved; forgotten, it is off the store. The
key AISStream kept before is dropped at the first start, the rest of the
radar kept. And the token never comes out: not in an answer, not in the
log. The store, a file of hex, is read for where the token is and is not.

  ais_web.py --host build/ais_web_host [-v]

Loopback only."""
import argparse
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import urllib.error
import urllib.parse
import urllib.request

ARGS = None
FAILS = []
LIVE = []                                     # the harnesses running, stopped whatever happens
LEGACY_KEY = "OLDKEY-c0ffee-legacy-web-0123456789abcdef"      # ais_web_host.c's
# Every character a token may have (ais_key_ok: printable ASCII but a space,
# '"' and '\\'), '&', '=', '+' and '%' among them, as the form must carry them.
ALPHABET = "".join(chr(c) for c in range(0x21, 0x7F) if chr(c) not in '"\\')


def token(tag, n=1023):
    """A token of the test's own, n characters, never a real one."""
    head = f"ak1.TOKEN-SECRET-{tag}-"
    return (head + ALPHABET * 12)[:n]


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what, flush=True)
    if not cond:
        FAILS.append(what)


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


class Knob:
    """One start of the firmware's settings API on a store that outlives it."""

    def __init__(self, store, legacy=False, env=None):
        self.port = free_port()
        args = [ARGS.host, store] + (["legacy"] if legacy else []) + ["serve"]
        self.p = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  text=True, env=dict(os.environ, SHIM_HTTP_PORT=str(self.port), **(env or {})))
        self.lines, self.answers, self.posts_ok = [], [], 0
        self.up = threading.Event()
        LIVE.append(self.p)
        threading.Thread(target=self._read, daemon=True).start()
        if not self.up.wait(10):
            raise RuntimeError("ais_web_host did not start")
        self.base = f"http://127.0.0.1:{self.port}"

    def _read(self):
        for line in self.p.stdout:
            self.lines.append(line.rstrip("\n"))
            if line.startswith("@READY"):
                self.up.set()

    def _ask(self, body=None):
        h = {"Content-Type": "application/x-www-form-urlencoded"} if body is not None else {}
        data = body.encode() if isinstance(body, str) else body
        r = urllib.request.Request(self.base + "/api/ais", data=data, headers=h)
        try:
            with urllib.request.urlopen(r, timeout=30) as resp:
                st, raw = resp.status, resp.read()
        except urllib.error.HTTPError as e:
            st, raw = e.code, e.read()
        text = raw.decode("utf-8", "replace")
        self.answers.append(text)
        return st, text

    def get(self):
        st, text = self._ask()
        return st, json.loads(text) if st == 200 else {}

    def post(self, fields=None, raw=None):
        st, text = self._ask(raw if raw is not None else urllib.parse.urlencode(fields))
        if st == 200:
            self.posts_ok += 1
        return st, text

    def stop(self):
        self.p.stdin.close()
        self.p.wait(timeout=10)
        return self.lines


def stored(store):
    """The store's vfo namespace: key -> (type, bytes)."""
    out = {}
    try:
        with open(store) as f:
            for line in f:
                ns, key, typ, hx = line.split()
                if ns == "vfo":
                    out[key] = (typ, b"" if hx == "-" else bytes.fromhex(hx))
    except FileNotFoundError:
        pass
    return out


def held(store, secret):
    """Whether the secret's bytes are anywhere in the store file."""
    try:
        with open(store) as f:
            return secret.encode().hex() in f.read()
    except FileNotFoundError:
        return False


def main():
    global ARGS
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", required=True)
    ap.add_argument("-v", "--verbose", action="store_true")
    ARGS = ap.parse_args()
    tmp = tempfile.mkdtemp(prefix="ais_web_")
    try:
        return run(tmp)
    finally:
        for p in LIVE:
            if p.poll() is None:
                p.kill()
                p.wait()
        shutil.rmtree(tmp, ignore_errors=True)      # the stores, the test's tokens in them


def run(tmp):
    secrets = [token("one"), token("two"), token("three"), token("four"), LEGACY_KEY]
    t1, t2, t3, t4 = secrets[:4]
    logs, answers = [], []
    store = os.path.join(tmp, "knob.store")

    def done(k):
        lines = k.stop()
        logs.extend(lines)
        answers.extend(k.answers)
        if ARGS.verbose:
            print("\n".join("    " + l for l in lines if not any(s in l for s in secrets)))
        return lines

    print("a new knob: no token, Open Waters the source", flush=True)
    k = Knob(store)
    st, a = k.get()
    check(st == 200 and a.get("key") is False and a.get("src") == 0, f"no token, source 0 ({st})")

    print("a token of 1023 characters, every character a token may have, form-encoded", flush=True)
    check(len(t1) == 1023 and all(c in ALPHABET for c in t1), "the test's token: 1023 characters")
    st, text = k.post({"src": "0", "key": t1})
    check(st == 200 and text == "ok", f"taken ({st})")
    st, a = k.get()
    check(a.get("key") is True, "the page told only that one is set")
    check(stored(store).get("aitoken") == ("s", t1.encode()), "kept whole on the store, as a string")

    print("another, every character %-escaped", flush=True)
    raw = "src=0&key=" + "".join(f"%{b:02X}" for b in t2.encode())
    check(len(raw) > 3000, f"a body of {len(raw)} bytes")
    st, text = k.post(raw=raw)
    check(st == 200 and stored(store).get("aitoken") == ("s", t2.encode()), f"taken, kept whole ({st})")
    check(not held(store, t1), "the one before gone from the store")

    print("one a character too long: refused, nothing kept", flush=True)
    st, text = k.post({"key": t2 + "x"})
    check(st == 400 and "too long" in text and "1023" in text, f"refused: too long ({st})")
    check(stored(store).get("aitoken") == ("s", t2.encode()), "the token before kept as it was")
    for what, bad in (("a space", "ak1.has space"), ("a quote", 'ak1."quoted'), ("a backslash", "ak1.back\\slash"),
                      ("a control character", "ak1.tab\there")):
        st, text = k.post({"key": bad})
        check(st == 400 and "character" in text, f"{what}: refused ({st})")
    check(stored(store).get("aitoken") == ("s", t2.encode()), "...the token before still kept")
    st, a = k.get()
    check(a.get("key") is True, "and still set")

    print("a paste with blanks round it: trimmed", flush=True)
    st, text = k.post({"key": "  " + t3 + "\r\n"})
    check(st == 200 and stored(store).get("aitoken") == ("s", t3.encode()), f"kept without them ({st})")

    print("the rest of the radar saved: the token as it was", flush=True)
    st, text = k.post({"src": "1", "url": "http://192.168.1.20:8100", "place": "Westende"})
    check(st == 200, f"saved ({st})")
    st, a = k.get()
    check(a.get("src") == 1 and a.get("url") == "http://192.168.1.20:8100" and a.get("key") is True,
          "your own AIS-catcher, the token still set")
    check(stored(store).get("aitoken") == ("s", t3.encode()), "the token untouched on the store")
    lines = done(k)
    check(any(l == f"@SAVED {k.posts_ok}" for l in lines), f"handed on once a save, never on a refusal ({k.posts_ok})")

    print("a restart: the token and the settings read back", flush=True)
    k = Knob(store)
    st, a = k.get()
    check(a.get("key") is True and a.get("src") == 1, "the token set, the AIS-catcher the source")

    print("forgotten: off the store", flush=True)
    st, text = k.post({"src": "0", "keyclear": "1"})
    st2, a = k.get()
    check(st == 200 and a.get("key") is False and a.get("src") == 0, f"no token, Open Waters again ({st})")
    check("aitoken" not in stored(store) and not held(store, t3), "nowhere in the store file")
    st, text = k.post({"key": t4, "keyclear": "1"})
    check(st == 200 and "aitoken" not in stored(store) and not held(store, t4), "forgetting wins over a new one")
    st, text = k.post(raw="key=" + "a" * 9000)
    check(st == 400 and "body size" in text, f"a body past 8 kB refused ({st})")
    done(k)

    print("a store that takes nothing: 500, and nothing saved", flush=True)
    k = Knob(store, env={"SHIM_NVS_FULL": "1"})
    st, text = k.post({"src": "1", "key": t1})
    check(st == 500 and "nothing was saved" in text, f"said so ({st})")
    st, a = k.get()
    check(a.get("key") is False and a.get("src") == 0, "no token, the source as it was")
    done(k)

    print("from v1.37.0: AISStream's key dropped at the first start, the rest kept", flush=True)
    store2 = os.path.join(tmp, "legacy.store")
    k = Knob(store2, legacy=True)
    st, a = k.get()
    check(a.get("key") is False and a.get("src") == 0, "no token: Open Waters asks its own")
    check(a.get("place") == "Zeebrugge" and a.get("url") == "http://192.168.1.20:8100" and
          a.get("watch") == "205123000" and a.get("range") == 7, "the middle, the AIS-catcher, the list, the range kept")
    s = stored(store2)
    check("aikey" not in s and not held(store2, LEGACY_KEY), "the old key nowhere in the store file")
    lines = done(k)
    check(any("AISStream.io key kept before is dropped" in l for l in lines), "the drop said in the log")
    k = Knob(store2)
    st, a = k.get()
    check(a.get("key") is False and "aikey" not in stored(store2), "a restart: still none, nothing back")
    done(k)

    print("the token never out", flush=True)
    leaked = [i for i, s in enumerate(secrets) if any(s in t for t in answers) or any(s in l for l in logs)]
    check(not leaked, "in no answer and no line of the log")
    check(not any(s[:24] in t for s in secrets for t in answers + logs), "...not even its first 24 characters")

    print(f"ais_web.py: {len(FAILS)} failed", flush=True)
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
