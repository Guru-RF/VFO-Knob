#!/usr/bin/env python3
"""A speaker-mic's PTT keys (GitHub #54) in /api/bt and on the configuration
page: the knob's own webcfg.c and index.html, on flex_web_host (the
multiflex firmware, whose headset keys a radio) and owrx_web_host (a
receiver's, whose headset keys nothing). web_stubs.c's Bluetooth link stands
in for the second chip: VFO_STUB_BT_NAME, a headset of that name connected;
VFO_STUB_BT_OLD, a second chip whose firmware came before the keys. Made-up
addresses only; KST_vHMIC010 is the speaker-mic's model, as the issue names
it.

  api    /api/bt's ptt_keys, off until chosen, behind the login. do=pttkeys:
         on=1 refused with no address (400), where the firmware's headset
         keys no radio (409) or the second chip does not take the keys (409),
         and without the login (401); taken for the headset's address, and
         said so; on=0 always taken.
  page   the option hidden with no second chip and for a headset of another
         name; shown, unticked, for a KST_ one. Ticked, it posts on=1 for
         that address and the PTT button's row shows; unticked, on=0 and the
         row goes; read again, the knob's choice. An old second chip: shown,
         not to be ticked, with its note. A receiver's page: never shown.

  bt_web.py --host BIN [--other-host BIN] [--chromium PATH] [--only api,page] [-v]

Loopback only: run it in a network namespace of its own."""
import argparse
import base64
import json
import os
import shutil
import sys
import tempfile
import urllib.parse

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import owrx_web as ow  # noqa: E402  the browser, as there
import flex_web as fw  # noqa: E402  the knob on a settings file, as there

ARGS = None
FAILS = []
KST = "KST_vHMIC010"
OTHER = "Headset 2000"
BDA = "02:00:00:00:54:01"           # web_stubs.c's made-up, locally administered address
Q = urllib.parse.quote(BDA, safe="")
WRONG = "Basic " + base64.b64encode(b"admin:not-the-password").decode()
READY = "typeof BT!=='undefined'&&!!BT&&!!BT.at"
STATE = """({sec:!$('btsec').hidden, row:!$('btpkrow').hidden, note:!$('btpknote').hidden,
            old:!$('btpkold').hidden, checked:$('btpk').checked, disabled:$('btpk').disabled,
            button:$('btrows').textContent.includes('PTT button')})"""
# What the page posts, as it posts it.
POSTS = """(()=>{ if(window.__posts) return true; window.__posts=[]; const of=window.fetch;
  window.fetch=(u,o)=>{ if(o&&o.method==='POST') window.__posts.push(String(u)+' '+String(o.body));
                        return of(u,o) }; return true })()"""


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what, flush=True)
    if not cond:
        FAILS.append(what)


class Boot:
    """One boot of a page host on a settings file of its own, its password
    chosen; the second chip as asked."""

    def __init__(self, host, name=None, old=False):
        self.host, self.env = host, {}
        if name is not None:
            self.env["VFO_STUB_BT_NAME"] = name
        if old:
            self.env["VFO_STUB_BT_OLD"] = "1"

    def __enter__(self):
        self.dir = tempfile.mkdtemp(prefix="bt-web-")
        self.k = fw.Knob(os.path.join(self.dir, "nvs"), env=self.env, host=self.host)
        return self.k

    def __exit__(self, *exc):
        self.k.stop()
        shutil.rmtree(self.dir, ignore_errors=True)


def keys(k):
    st, _, j = k.req("/api/bt")
    return j.get("ptt_keys") if st == 200 and isinstance(j, dict) else None


def pttkeys(k, body, auth=ow.AUTH):
    st, _, said = k.req("/api/bt", body, auth=auth)
    return st, said


OFF = {"firmware": True, "chip": True, "on": False, "bda": "", "held": False, "presses": 0}


def case_api():
    with Boot(ARGS.host) as k:
        st, _, j = k.req("/api/bt")
        pk = j.get("ptt_keys") if st == 200 and isinstance(j, dict) else None
        check(st == 200 and j.get("companion") is False and pk == dict(OFF, chip=False),
              f"no second chip: the firmware takes the keys, the chip does not answer, off ({st} {pk!r})")
    with Boot(ARGS.host, KST) as k:
        st, _, j = k.req("/api/bt")
        check(st == 200 and j.get("name") == KST and j.get("link") == "connected" and j.get("bda") == BDA
              and j.get("kind") == "headset", f"the stub's headset connected: {KST} at {BDA}")
        check(j.get("ptt_keys") == OFF, f"its keys off until chosen ({j.get('ptt_keys')!r})")
        st, _, _ = k.req("/api/bt", auth=None)
        check(st == 401, f"/api/bt behind the login ({st})")
        for auth, who in ((None, "no login"), (WRONG, "a wrong password")):
            st, _ = pttkeys(k, f"do=pttkeys&bda={Q}&on=1", auth=auth)
            check(st == 401 and keys(k) == OFF, f"do=pttkeys with {who}: 401, nothing kept ({st})")
        st, said = pttkeys(k, "do=pttkeys&on=1")
        check(st == 400 and keys(k) == OFF, f"on=1 with no address: 400, nothing kept ({st} {said!r})")
        st, said = pttkeys(k, f"do=pttkeys&bda={Q}&on=1")
        pk = keys(k)
        check(st == 200 and pk == dict(OFF, on=True, bda=BDA), f"on=1 for its address: kept, for it ({st} {pk!r})")
        st, said = pttkeys(k, f"do=pttkeys&bda={Q}&on=0")
        pk = keys(k)
        check(st == 200 and pk == OFF, f"on=0: off again, no address kept ({st} {pk!r})")
    with Boot(ARGS.host, KST, old=True) as k:
        pk = keys(k)
        check(pk == dict(OFF, chip=False), f"a second chip from before the keys: chip false ({pk!r})")
        st, said = pttkeys(k, f"do=pttkeys&bda={Q}&on=1")
        check(st == 409 and "update" in str(said) and keys(k) == dict(OFF, chip=False),
              f"on=1 refused, 409, its update named, nothing kept ({st} {said!r})")
        st, _ = pttkeys(k, f"do=pttkeys&bda={Q}&on=0")
        check(st == 200 and not keys(k)["on"], f"on=0 taken all the same ({st})")
    if ARGS.other_host:
        with Boot(ARGS.other_host, KST) as k:
            pk = keys(k)
            check(pk == dict(OFF, firmware=False), f"a receiver's firmware: its headset keys no radio ({pk!r})")
            st, said = pttkeys(k, f"do=pttkeys&bda={Q}&on=1")
            check(st == 409 and "keys no radio" in str(said) and not keys(k)["on"],
                  f"on=1 refused, 409, nothing kept ({st} {said!r})")
            st, _ = pttkeys(k, f"do=pttkeys&bda={Q}&on=0")
            check(st == 200 and not keys(k)["on"], f"on=0 taken ({st})")


def page(host, name=None, old=False, ready=READY):
    """The configuration page, read, on a boot of its own: its knob and
    browser, both stopped by the caller."""
    boot = Boot(host, name, old)
    k = boot.__enter__()
    b = ow.Browser(k)
    ok = b.go("/config", ready)
    return boot, k, b, ok


def stop(boot, b):
    b.stop()
    boot.__exit__()


def bt_posts(b):
    return [p for p in (b.js("window.__posts") or []) if p.startswith("/api/bt ")]


def case_page():
    boot, k, b, ok = page(ARGS.host)
    try:
        check(ok, "the multiflex page with no second chip: read")
        s = b.js(STATE)
        check(not s["row"] and not s["note"] and not s["old"], f"...no speaker-mic option ({s})")
    finally:
        stop(boot, b)

    boot, k, b, ok = page(ARGS.host, OTHER, ready=READY + "&&!$('btsec').hidden")
    try:
        check(ok, f"a headset named {OTHER!r} connected: its section shown")
        s = b.js(STATE)
        check(s["sec"] and not s["row"] and not s["note"] and not s["old"], f"...no speaker-mic option for it ({s})")
    finally:
        stop(boot, b)

    boot, k, b, ok = page(ARGS.host, KST, ready=READY + "&&!$('btpkrow').hidden")
    try:
        check(ok, f"{KST} connected: the option shown")
        s = b.js(STATE)
        check(not s["checked"] and not s["disabled"] and s["note"] and not s["old"] and not s["button"],
              f"...unticked, to be ticked, with its note; no PTT button row yet ({s})")
        b.js(POSTS)
        b.js("$('btpk').click()")
        check(b.until("$('btpk').checked&&$('btrows').textContent.includes('PTT button')", 10, "the PTT button's row"),
              "ticked: the PTT button's row shows")
        on = f"/api/bt do=pttkeys&bda={Q}&on=1"
        posts = bt_posts(b)
        check(posts == [on], f"...one POST: on=1, for its address ({posts!r})")
        check(keys(k) == dict(OFF, on=True, bda=BDA), f"...the knob has it on, for {BDA}")
        rows = b.text("#btrows")
        check("PTT buttonup 0 presses" in rows, f"...the button up, no presses yet ({rows!r})")
        check(b.text("#btmsg") == f"{KST}: its PTT button transmits.", f"...and says so ({b.text('#btmsg')!r})")
        b.js("$('btpk').click()")
        check(b.until("!$('btpk').checked&&!$('btrows').textContent.includes('PTT button')", 10, "the row gone"),
              "unticked: the row goes")
        posts = bt_posts(b)
        check(posts == [on, on.replace("on=1", "on=0")], f"...on=0 posted ({posts!r})")
        check(keys(k) == OFF, "...the knob has it off")
        b.js("$('btpk').click()")
        b.until("$('btpk').checked&&$('btrows').textContent.includes('PTT button')", 10, "on again")
        check(b.go("/config", READY + "&&!$('btpkrow').hidden&&$('btpk').checked"),
              "on again, the page read again: ticked, as the knob keeps it")
    finally:
        stop(boot, b)

    boot, k, b, ok = page(ARGS.host, KST, old=True, ready=READY + "&&!$('btpkrow').hidden")
    try:
        check(ok, "a second chip from before the keys: the option shown")
        s = b.js(STATE)
        check(s["disabled"] and not s["checked"] and s["old"], f"...not to be ticked; the note on its update ({s})")
    finally:
        stop(boot, b)

    if ARGS.other_host:
        boot, k, b, ok = page(ARGS.other_host, KST, ready=READY + "&&!$('btsec').hidden")
        try:
            check(ok, f"a receiver's page with {KST} connected: its section shown")
            s = b.js(STATE)
            check(not s["row"] and not s["note"] and not s["old"], f"...no speaker-mic option ({s})")
        finally:
            stop(boot, b)


CASES = ["api", "page"]


def main():
    global ARGS
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", required=True)
    ap.add_argument("--other-host", default="")
    ap.add_argument("--chromium", default=shutil.which("chromium") or shutil.which("chromium-browser")
                    or shutil.which("google-chrome") or "")
    ap.add_argument("--only", default="")
    ap.add_argument("-v", "--verbose", action="store_true")
    ARGS = ap.parse_args()
    ow.ARGS = fw.ARGS = ARGS
    # Asked of each boot alone: none from this test's own environment.
    for v in ("VFO_STUB_BT_NAME", "VFO_STUB_BT_OLD"):
        os.environ.pop(v, None)
    only = [c for c in ARGS.only.split(",") if c] or CASES
    for c in only:
        if c == "page" and not ARGS.chromium:
            print("page: no Chromium to drive the page: skipped")
            continue
        print(f"{c}:", flush=True)
        globals()["case_" + c]()
    print(f"{len(FAILS)} failed" if FAILS else "all passed")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
