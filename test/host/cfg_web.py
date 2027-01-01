#!/usr/bin/env python3
"""Two settings that are the network Icom's alone -- the IC-9700's uplink in
satellite mode (GitHub #18, "sattrk") and FM and AM's channel step (GitHub
#34, "chstep") -- on the configuration page and in /api/config of SVXConnect, both OpenX6X00
transports and both Icom transports (cfg_web_host.c, webcfg.c and index.html).
The rows are asked of the browser's layout, not of their
hidden attribute: a row with the page's .grid class is laid out by that
rule whatever the attribute says, unless the stylesheet says otherwise.

  api    all but icom: neither setting in /api/config or
         /api/status; one written is ignored -- answered 200 as any setting
         a firmware has not, the settings beside it kept, net_prov never
         called. icom: both there, 0 until set; set, read back; the uplink
         clamped to its three, a step that is no channel's left as it was.
  turn   saving the same cable position again reapplies the rotation.
  page   all but icom: no row and no note for either, before the
         knob's settings arrive, after, and read again; a save sends
         neither. icom: none before the settings arrive; then both rows and
         their notes, their choices and defaults as they were; chosen, saved
         and read again, on the page and on the knob; a save with nothing
         chosen sends the uplink as it is and no step.

  cfg_web.py --svx BIN --icom BIN --icombt BIN --openx6bt BIN --openx6x00 BIN
             [--chromium PATH]
             [--only api,turn,page] [--shots DIR] [-v]

--shots DIR: a picture of each page (PNG), for a person to look at.
Loopback only."""
import argparse
import base64
import os
import shutil
import sys
import tempfile
import time
import urllib.parse

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import owrx_web as ow  # noqa: E402  the browser, as there
import flex_web as fw  # noqa: E402  the knob on a settings file, as there

ARGS = None
FAILS = []
ROWS = ("satrow", "satnote", "chsteprow", "chstepnote")
# As a browser lays them out: a box, and not display:none.
SHOWN = """(()=>{const o={};for(const id of %s){const e=$(id);
  o[id]=!!e&&e.getClientRects().length>0&&getComputedStyle(e).display!=='none'}return o})()""" % (list(ROWS),)
READY = "typeof RADIO!=='undefined'&&RADIO===%r"
SAT_LABEL = "IC-9700 in satellite mode: the uplink, on a turn"
SAT_OPTS = [["0", "Stays: the knob moves the downlink alone"], ["1", "Moves the same way (normal tracking)"],
            ["2", "Moves the other way (reverse tracking)"]]
STEP_LABEL = "FM and AM from 27 MHz: the step"
STEP_OPTS = [["0", "Off: the digit's decade, as in SSB"], ["5000", "5 kHz"], ["6250", "6.25 kHz"],
             ["12500", "12.5 kHz"], ["25000", "25 kHz"], ["50000", "50 kHz"]]
FIELD = """(id=>({label:document.querySelector('label[for='+id+']').textContent, value:$(id).value,
  opts:[...$(id).options].map(o=>[o.value,o.textContent])}))(%r)"""
POSTS = """(()=>{ if(window.__posts) return true; window.__posts=[]; const of=window.fetch;
  window.fetch=(u,o)=>{ if(o&&o.method==='POST') window.__posts.push(String(u)+' '+String(o.body));
                        return of(u,o) }; return true })()"""
CHOOSE = """((id,v)=>{const e=$(id);e.value=v;e.dispatchEvent(new Event('input'));
  e.dispatchEvent(new Event('change'))})(%r,%r)"""


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what, flush=True)
    if not cond:
        FAILS.append(what)


class Boot:
    """One boot of a page host on a settings file of its own, its password chosen."""

    def __init__(self, host):
        self.host = host

    def __enter__(self):
        self.dir = tempfile.mkdtemp(prefix="cfg-web-")
        self.k = fw.Knob(os.path.join(self.dir, "nvs"), host=self.host, choose=False)
        # The HTTP shim announces its socket before webcfg registers /api/config.
        deadline = time.monotonic() + 10
        while "@CFG_READY" not in self.k.lines:
            if time.monotonic() >= deadline:
                self.__exit__()
                raise RuntimeError("webcfg did not finish registering its handlers")
            time.sleep(0.01)
        self.k.choose()
        return self.k

    def __exit__(self, *exc):
        self.k.stop()
        shutil.rmtree(self.dir, ignore_errors=True)


def said(k, what):
    return [ln for ln in k.lines if ln.startswith(what)]


def firmwares():
    return (("svxconnect", ARGS.svx), ("icombt", ARGS.icombt),
            ("openx6bt", ARGS.openx6bt), ("openx6x00", ARGS.openx6x00))


# ------------------------------------------------------------------ the API

def case_api():
    for name, host in firmwares():
        with Boot(host) as k:
            st, c = k.api("/api/config")
            check(st == 200 and c.get("radio") == name, f"{name}: /api/config says it is {c.get('radio')!r}")
            check("sattrk" not in c and "chstep" not in c,
                  f"{name}: no sattrk, no chstep in /api/config ({c.get('sattrk')!r}, {c.get('chstep')!r})")
            st, s = k.api("/api/status")
            check(st == 200 and "chstep" not in s and "sattrk" not in s, f"{name}: none in /api/status")
            st, body = k.api("/api/config", {"sattrk": "2", "chstep": "12500", "bright": "55", "txmic": "1"})
            st2, c = k.api("/api/config")
            check(st == 200 and body == "ok", f"{name}: both written: answered as any setting it has not ({st} {body!r})")
            check(c.get("bright") == 55 and c.get("txmic") == 1,
                  f"{name}: ...the settings beside them kept (bright {c.get('bright')!r}, txmic {c.get('txmic')!r})")
            check("sattrk" not in c and "chstep" not in c, f"{name}: ...and still neither to read")
            check(not said(k, "@SATTRK") and not said(k, "@CHSTEP"),
                  f"{name}: ...net_prov never asked to keep either ({said(k, '@SATTRK') + said(k, '@CHSTEP')!r})")
    with Boot(ARGS.icom) as k:
        st, c = k.api("/api/config")
        check(st == 200 and c.get("radio") == "icom", f"icom: /api/config says it is {c.get('radio')!r}")
        check(c.get("sattrk") == 0 and c.get("chstep") == 0,
              f"icom: sattrk 0 and chstep 0 until set ({c.get('sattrk')!r}, {c.get('chstep')!r})")
        for v in (1, 2, 0, 2):
            st, body = k.api("/api/config", {"sattrk": str(v)})
            got = k.api("/api/config")[1].get("sattrk")
            check(st == 200 and got == v, f"icom: sattrk={v} written, read back ({st}, {got!r})")
        k.api("/api/config", {"sattrk": "9"})
        check(k.api("/api/config")[1].get("sattrk") == 2, "icom: sattrk=9 clamped to 2, reverse, as before")
        k.api("/api/config", {"sattrk": "0", "bright": "40"})
        c = k.api("/api/config")[1]
        check(c.get("sattrk") == 0 and c.get("bright") == 40, "icom: sattrk=0 beside another setting: both kept")
        k.api("/api/config", {"bright": "45"})
        k.api("/api/config", {"sattrk": "1"})
        k.api("/api/config", {"bright": "50"})
        check(k.api("/api/config")[1].get("sattrk") == 1, "icom: a save without sattrk leaves it as it was")
        for v in (12500, 5000, 0, 25000):
            k.api("/api/config", {"chstep": str(v)})
            got = k.api("/api/config")[1].get("chstep")
            check(got == v, f"icom: chstep={v} written, read back ({got!r})")
        k.api("/api/config", {"chstep": "7"})
        check(k.api("/api/config")[1].get("chstep") == 25000, "icom: chstep=7, no channel's step, left as it was")
        st, s = k.api("/api/status")
        check(st == 200 and s.get("chstep") == 25000, f"icom: /api/status has the step ({s.get('chstep')!r})")


def case_turn():
    with Boot(ARGS.icom) as k:
        positions = (0, 0, 1, 1)
        statuses = [k.api("/api/config", {"turn": str(v)})[0] for v in positions]
        expected = [f"@UI_TURNED {v}" for v in positions]
        rotated = k.until(lambda: said(k, "@UI_TURNED") == expected, 2, "one rotation per save")
        check(all(st == 200 for st in statuses) and rotated,
              f"saving top twice and bottom twice reapplies each position ({said(k, '@UI_TURNED')!r})")


# ------------------------------------------------------------------ the page

def settle(b, secs=1.5):
    """The page's own work after its settings arrive: let it finish."""
    time.sleep(secs)
    return b.js(SHOWN)


def shot(b, name):
    if not ARGS.shots:
        return
    os.makedirs(ARGS.shots, exist_ok=True)
    b.cdp.send("Emulation.setDeviceMetricsOverride", width=900, height=5200, deviceScaleFactor=1, mobile=False)
    r = b.cdp.send("Page.captureScreenshot", format="png")
    b.cdp.send("Emulation.clearDeviceMetricsOverride")
    with open(os.path.join(ARGS.shots, name + ".png"), "wb") as f:
        f.write(base64.b64decode(r["data"]))


def first_paint(b, name):
    """The page with the knob's settings not arrived: /api/config refused in
    the browser, the markup and the stylesheet alone."""
    b.cdp.send("Network.setBlockedURLs", urls=["*/api/config*"])
    ok = b.go("/config", "document.readyState==='complete'&&typeof $==='function'&&!!$('chsteprow')")
    # Check layout as soon as the document loads and again with the request failed.
    initial = b.js(SHOWN)
    check(not any(initial.values()), f"{name}: no rows or notes on first load ({initial})")
    s = settle(b, 1.0)
    check(ok and b.js("typeof RADIO!=='undefined'&&RADIO===''"), f"{name}: the page with its settings not arrived")
    check(not any(s.values()), f"{name}: ...no row, no note for either ({s})")
    shot(b, f"{name}-1-before-settings")
    b.cdp.send("Network.setBlockedURLs", urls=[])


def config_posts(b):
    out = []
    for p in b.js("window.__posts") or []:
        if p.startswith("/api/config "):
            out.append(dict(urllib.parse.parse_qsl(p.split(" ", 1)[1], keep_blank_values=True)))
    return out


def page_without(name, host):
    with Boot(host) as k:
        b = ow.Browser(k)
        try:
            first_paint(b, name)
            check(b.go("/config", READY % name), f"{name}: the page, its settings read")
            s = settle(b)
            check(not any(s.values()), f"{name}: ...no row, no note for either ({s})")
            if name in ("openx6bt", "openx6x00"):
                bluetooth = b.js("$('obsec').getClientRects().length > 0")
                check(bluetooth == (name == "openx6bt"), f"{name}: Bluetooth section matches the transport")
            shot(b, f"{name}-2-settings-read")
            time.sleep(3)                      # the status asked again, as it is every 2 s
            s = b.js(SHOWN)
            check(not any(s.values()), f"{name}: ...nor after the status is asked again ({s})")
            check(b.go("/config", READY % name), f"{name}: the page read again")
            s = settle(b)
            check(not any(s.values()), f"{name}: ...no row, no note for either ({s})")
            b.js(POSTS)
            ow.save(b)
            posts = config_posts(b)
            check(len(posts) == 1 and "sattrk" not in posts[0] and "chstep" not in posts[0],
                  f"{name}: a save posts /api/config once, with no sattrk and no chstep ({posts!r})")
            check(not said(k, "@SATTRK") and not said(k, "@CHSTEP"), f"{name}: ...and net_prov keeps neither")
            s = b.js(SHOWN)
            check(not any(s.values()), f"{name}: ...the rows still not there after the save ({s})")
        finally:
            b.stop()


def page_icom():
    name = "icom"
    with Boot(ARGS.icom) as k:
        b = ow.Browser(k)
        try:
            first_paint(b, name)
            check(b.go("/config", READY % name + "&&!$('chsteprow').hidden&&!$('satrow').hidden"),
                  "icom: the page, its settings read")
            s = settle(b)
            check(all(s.values()), f"icom: ...both rows and both notes laid out ({s})")
            shot(b, "icom-2-settings-read")
            sat, step = b.js(FIELD % "sattrk"), b.js(FIELD % "chstep")
            check(sat == {"label": SAT_LABEL, "value": "0", "opts": SAT_OPTS},
                  f"icom: the uplink's label, its three choices, Stays until set ({sat})")
            check(step == {"label": STEP_LABEL, "value": "0", "opts": STEP_OPTS},
                  f"icom: the step's label, its six choices, Off until set ({step})")
            b.js(POSTS)
            b.js(CHOOSE % ("sattrk", "2"))
            b.js(CHOOSE % ("chstep", "12500"))
            msg = ow.save(b)
            posts = config_posts(b)
            check(len(posts) == 1 and posts[0].get("sattrk") == "2" and posts[0].get("chstep") == "12500",
                  f"icom: reverse and 12.5 kHz chosen, saved: one POST with both ({msg!r}, "
                  f"{[(p.get('sattrk'), p.get('chstep')) for p in posts]!r})")
            c = k.api("/api/config")[1]
            check(c.get("sattrk") == 2 and c.get("chstep") == 12500,
                  f"icom: ...the knob has them ({c.get('sattrk')!r}, {c.get('chstep')!r})")
            check(said(k, "@SATTRK") == ["@SATTRK 2"] and said(k, "@CHSTEP") == ["@CHSTEP 12500"],
                  f"icom: ...net_prov asked once for each ({said(k, '@SATTRK') + said(k, '@CHSTEP')!r})")
            check(b.go("/config", READY % name + "&&$('sattrk').value==='2'&&$('chstep').value==='12500'"),
                  "icom: the page read again: reverse and 12.5 kHz, as the knob keeps them")
            s = settle(b)
            check(all(s.values()), f"icom: ...both rows and both notes laid out ({s})")
            shot(b, "icom-3-read-again")
            b.js(POSTS)
            ow.save(b)
            posts = config_posts(b)
            check(len(posts) == 1 and posts[0].get("sattrk") == "2" and "chstep" not in posts[0],
                  f"icom: a save with nothing chosen: the uplink as it is, no step sent "
                  f"({[(p.get('sattrk'), p.get('chstep')) for p in posts]!r})")
            b.js(CHOOSE % ("sattrk", "1"))
            b.js(CHOOSE % ("chstep", "0"))
            ow.save(b)
            c = k.api("/api/config")[1]
            check(c.get("sattrk") == 1 and c.get("chstep") == 0,
                  f"icom: normal and Off chosen, saved: the knob has them ({c.get('sattrk')!r}, {c.get('chstep')!r})")
        finally:
            b.stop()


def case_page():
    for name, host in firmwares():
        page_without(name, host)
    page_icom()


CASES = ["api", "turn", "page"]


def main():
    global ARGS
    ap = argparse.ArgumentParser()
    ap.add_argument("--svx", required=True)
    ap.add_argument("--icom", required=True)
    ap.add_argument("--icombt", required=True)
    ap.add_argument("--openx6bt", required=True)
    ap.add_argument("--openx6x00", required=True)
    ap.add_argument("--chromium", default=shutil.which("chromium") or shutil.which("chromium-browser")
                    or shutil.which("google-chrome") or "")
    ap.add_argument("--only", default="")
    ap.add_argument("--shots", default="")
    ap.add_argument("-v", "--verbose", action="store_true")
    ARGS = ap.parse_args()
    ARGS.host = ARGS.icom
    ow.ARGS = fw.ARGS = ARGS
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
