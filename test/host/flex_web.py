#!/usr/bin/env python3
"""The MIC profile note the multiflex firmware's configuration page keeps
(GitHub #31): flex_web_host (components/webcfg and components/flex_client's
flex_mic_web.c on the PC, the knob's own pages embedded as the firmware embeds
them, and no radio), over HTTP and in headless Chromium, driven over its
DevTools protocol as owrx_web.py drives it (its classes, imported).

  api     /api/flexprofile behind the page's login: none, a wrong one, the
          shipped one before another is chosen -- refused, nothing kept; the
          radio's default at first; a name kept, the same again and again;
          anything else refused, the name as it was -- another field, a
          transmit or a global profile, two names, a name no profile can
          have, a body too long, a raw NUL byte anywhere in it (a field
          hidden after one among them); kept over a restart, and the radio's
          default the same way; settings that take nothing, said, nothing
          kept; /api/config as it was, and a save of its own leaves the name
          alone; no note's text in the log; the radio called for none of it
  page    the page's MIC profile note: its title and first words a note,
          the choice and its button too; no note at first, the warning
          about VOX, no transmit or global profile; a name saved, and there
          after a reload; one no profile can have, or none typed, refused,
          the name as it was; cleared, the radio's default; each save its
          own, the page's Save another's; hidden while the shipped password
          stands; a refusal that is no JSON, said; the radio called for none
          of it
  other   another firmware's page (--other-host: owrx_web_host): no MIC
          profile, and /api/flexprofile never asked for

  flex_web.py --host BIN [--other-host BIN] [--chromium PATH] [--only a,b] [-v]

Loopback only: run it in a network namespace of its own."""
import argparse
import base64
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import urllib.error
import urllib.parse
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import owrx_web as ow  # noqa: E402  the browser and the knob, as there

ARGS = None
FAILS = []
URL = "/api/flexprofile"
WRONG = "Basic " + base64.b64encode(b"admin:not-the-password").decode()


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what, flush=True)
    if not cond:
        FAILS.append(what)


class Knob(ow.Knob):
    """One boot of the knob: flex_web_host (or --other-host) on a settings
    file that outlives it, its password chosen unless asked not to."""

    def __init__(self, nvs, env=None, choose=True, host=None):
        self.dir = None
        self.port = ow.free_port()
        self.lines = []
        self.p = subprocess.Popen([host or ARGS.host, nvs, "web", "serve"], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                  env=dict(os.environ, SHIM_HTTP_PORT=str(self.port), **(env or {})))
        self.up = threading.Event()
        threading.Thread(target=self._read, daemon=True).start()
        if not self.up.wait(10):
            raise RuntimeError("the knob's web server did not start")
        self.base = f"http://127.0.0.1:{self.port}"
        if choose:
            self.choose()

    def choose(self):
        st, body = self.api("/api/config", {"user": "admin", "webpass": ow.TEST_PW}, auth=ow.SHIPPED)
        if st != 200:
            raise RuntimeError(f"the knob's password not chosen: {st} {body!r}")

    def req(self, path, body=None, auth=ow.AUTH):
        """A request as it is: its body bytes, its login or none. Its status,
        headers and body, a JSON one read."""
        h = {"Authorization": auth} if auth else {}
        if body is not None:
            h["Content-Type"] = "application/x-www-form-urlencoded"
        r = urllib.request.Request(self.base + path, headers=h,
                                   data=body.encode() if isinstance(body, str) else body)
        try:
            with urllib.request.urlopen(r, timeout=30) as resp:
                st, hd, raw = resp.status, resp.headers, resp.read()
        except urllib.error.HTTPError as e:
            st, hd, raw = e.code, e.headers, e.read()
        try:
            return st, hd, json.loads(raw)
        except ValueError:
            return st, hd, raw.decode(errors="replace")

    def mic(self):
        st, _, j = self.req(URL)
        return j.get("mic") if st == 200 and isinstance(j, dict) else None

    def radio_calls(self):
        """What the knob asked of the radio, as flex_web_host says it."""
        return [l for l in self.lines if l.startswith("@RADIO")]

    def stop(self):
        try:
            self.p.stdin.close()
            self.p.wait(10)
        except (OSError, subprocess.TimeoutExpired):
            self.p.kill()


def config(k):
    st, c = k.api("/api/config")
    return c if st == 200 and isinstance(c, dict) else {}


def steady(k):
    """/api/config's fields that stay as they are while nothing is saved."""
    a, b = config(k), config(k)
    return {key for key in a if a.get(key) == b.get(key)}


BAD = [
    ("mic=Kn%22ob", "a double quote"), ("mic=%G1", "a broken escape"), ("mic=Knob*", "a star"),
    ("mic=a%5Eb", "a caret"), ("mic=+Knob", "a leading space"), ("mic=Knob+", "a trailing space"),
    ("mic=a%7Cb", "a bar"), ("mic=a%3Db", "an equals sign"), ("mic=a%5Cb", "a backslash"),
    ("mic=Caf%C3%A9", "not ASCII"), ("mic=a%00b", "a NUL"), ("mic=a%0Ab", "a line break"),
    ("mic=" + "x" * 41, "41 characters"),
    ("tx=VFO-Knob", "a transmit profile"), ("global=Contest", "a global profile"),
    ("mic=VFO-Knob&tx=VFO-Knob", "a MIC and a transmit profile"),
    ("tx=VFO-Knob&mic=VFO-Knob", "...the other way round"),
    ("mic=A&mic=B", "two MIC profiles"), ("mic=A&", "an empty field beside it"), ("mic", "no ="),
    ("", "nothing at all"), ("mic=" + "x" * 400, "a body too long"),
]

# Raw NUL bytes in the body as sent, its Content-Length counting them: a
# string read stops at a NUL, so what comes before it would be taken and a
# field after it never seen. Each refused, before the form is read at all.
RAW_NUL = [
    (b"mic=Hidden\x00&tx=VFO-Knob", "a raw NUL, a transmit profile hidden after it"),
    (b"mic=Hidden\x00&global=Contest", "a raw NUL, a global profile hidden after it"),
    (b"mic=Hidden\x00", "a raw NUL at the end"),
    (b"mic=Hid\x00den", "a raw NUL inside the name"),
    (b"\x00mic=Hidden", "a raw NUL first"),
]


def case_api():
    d = tempfile.mkdtemp(prefix="flex-web-")
    nvs = os.path.join(d, "nvs")
    k = Knob(nvs, choose=False)
    try:
        # The shipped password: the page asks for another first, and nothing else answers.
        st, _, _ = k.req(URL, auth=ow.SHIPPED)
        check(st == 403, f"the shipped password: the MIC profile not given out yet ({st})")
        st, _, _ = k.req(URL, "mic=VFO-Knob", auth=ow.SHIPPED)
        check(st == 403, f"...nor kept ({st})")
        k.choose()
        for auth, who in ((None, "no login"), (WRONG, "a wrong password"), (ow.SHIPPED, "the shipped password")):
            st, _, _ = k.req(URL, auth=auth)
            check(st == 401, f"{who}: GET refused ({st})")
            st, _, _ = k.req(URL, "mic=VFO-Knob", auth=auth)
            check(st == 401, f"{who}: POST refused ({st})")
        st, hd, j = k.req(URL)
        check(st == 200 and j == {"ok": True, "error": "", "warn": "", "mic": ""},
              f"the login: the radio's default at first, the MIC profile alone ({st} {j!r})")
        check((hd.get("Content-Type") or "").startswith("application/json") and hd.get("Cache-Control") == "no-store",
              f"...as JSON, never cached ({hd.get('Content-Type')!r}, {hd.get('Cache-Control')!r})")
        keep = steady(k)
        before = config(k)
        # A name, and the same again and again, as a person retries.
        st, _, j = k.req(URL, "mic=VFO-Knob")
        check(st == 200 and j.get("ok") is True and j.get("mic") == "VFO-Knob" and not j.get("error"),
              f"a name kept: {st} {j!r}")
        again = [k.req(URL, "mic=VFO-Knob")[0] for _ in range(4)]
        check(again == [200] * 4 and k.mic() == "VFO-Knob", f"...the same again, four times: {again}")
        st, _, j = k.req(URL, "mic=Default+FHM-1")
        check(st == 200 and j.get("mic") == "Default FHM-1", f"another, with a space in it: {st} {j!r}")
        st, _, j = k.req(URL, "mic=" + "y" * 40)
        check(st == 200 and j.get("mic") == "y" * 40, f"40 characters, the most a name has: {st}")
        k.req(URL, "mic=Default+FHM-1")
        for body, what in BAD:
            st, _, j = k.req(URL, body)
            ok = st == 400 and isinstance(j, dict) and j.get("ok") is False and j.get("error") and \
                j.get("mic") == "Default FHM-1"
            check(ok, f"refused, the name as it was: {what} ({st} {j!r})"[:200])
        check(k.mic() == "Default FHM-1", f"...and it is: {k.mic()!r}")
        for body, what in RAW_NUL:
            k.req(URL, "mic=Default+FHM-1")
            st, _, j = k.req(URL, body)
            ok = st == 400 and isinstance(j, dict) and j.get("ok") is False and j.get("error") and \
                j.get("mic") == "Default FHM-1"
            check(ok and k.mic() == "Default FHM-1",
                  f"refused, the note kept before as it was: {what} ({st} {j!r}, then {k.mic()!r})"[:200])
        check(not [l for l in k.lines if "Default FHM-1" in l or "Hidden" in l or "Hid" in l],
              f"the log: no note's text in it ({[l for l in k.lines if 'FHM' in l or 'Hid' in l][:3]})")
        after = config(k)
        same = all(after.get(key) == before.get(key) for key in keep)
        check(same and set(after) == set(before), "/api/config as it was, the MIC profile not in it")
        # The page's own settings saved: the name left alone.
        st, _ = k.api("/api/config", {"bright": "55"})
        check(st == 200 and config(k).get("bright") == 55 and k.mic() == "Default FHM-1",
              f"a setting of the page's own saved (brightness): the name left alone ({st})")
        check(k.radio_calls() == [], f"the radio called for none of it: {k.radio_calls()}")
        k.stop()
        # A restart: the name kept, on the settings.
        k = Knob(nvs)
        check(k.mic() == "Default FHM-1", f"after a restart: the name kept ({k.mic()!r})")
        st, _, j = k.req(URL, "mic=")
        check(st == 200 and j.get("mic") == "" and j.get("ok") is True, f"the radio's default: {st} {j!r}")
        st, _, j = k.req(URL, "mic=")
        check(st == 200 and j.get("mic") == "", f"...and again: {st}")
        check(k.radio_calls() == [], f"the radio called for none of it: {k.radio_calls()}")
        k.stop()
        k = Knob(nvs)
        check(k.mic() == "", f"after a restart: the radio's default still ({k.mic()!r})")
        k.req(URL, "mic=VFO-Knob")
        k.stop()
        # Settings that take nothing (a namespace full, as the shim has it):
        # said, and nothing kept.
        k = Knob(nvs, env={"SHIM_NVS_FULL": "1"})
        check(k.mic() == "VFO-Knob", f"the settings full: the name kept before ({k.mic()!r})")
        st, _, j = k.req(URL, "mic=Another")
        check(st == 500 and isinstance(j, dict) and j.get("ok") is False and "Not kept" in (j.get("error") or "")
              and j.get("mic") == "VFO-Knob", f"...another not kept, and said: {st} {j!r}")
        check(k.mic() == "VFO-Knob", f"...the name as it was ({k.mic()!r})")
        check(k.radio_calls() == [], f"the radio called for none of it: {k.radio_calls()}")
    finally:
        k.stop()
        shutil.rmtree(d, ignore_errors=True)


# ------------------------------------------------------------------ the page

FETCHES = ("(()=>{if(window.__f)return;window.__f=[];const f=window.fetch;"
           "window.fetch=(u,o)=>{__f.push([(o&&o.method)||'GET',new URL(String(u),location.href).pathname,"
           "o&&o.body?String(o.body):'']);return f(u,o)}})()")


NAMEBOX = "$('fmname').getClientRects().length>0"     # the name's box, on the page


def fetched(b):
    """What the page asked for since FETCHES, or since this was last asked:
    [method, path, body], each."""
    return b.js("window.__f.splice(0)")


def mic_save(b):
    b.js("$('fmmsg').textContent='';$('fmsave').click()")
    return b.until("$('fmmsg').textContent&&!/…$/.test($('fmmsg').textContent)&&$('fmmsg').textContent", 10,
                   "the MIC profile's save")


def case_page():
    d = tempfile.mkdtemp(prefix="flex-web-page-")
    nvs = os.path.join(d, "nvs")
    k = Knob(nvs, choose=False)
    b = ow.Browser(k, auth=ow.SHIPPED)
    try:
        check(b.go("/config", "document.body&&document.body.classList.contains('pwforce')"),
              "the shipped password: the page asks for another first")
        check(b.js("!!$('fmsec')&&getComputedStyle($('fmsec')).display==='none'"),
              "...the MIC profile hidden meanwhile")
        k.choose()
        b.login(ow.AUTH)
        check(b.go("/config", "!!$('fmsec')&&!$('fmsec').hidden&&$('fmwhich').options.length===2"),
              "the multiflex page: its MIC profile note")
        title = b.js("$('fmsec').querySelector('h2').textContent")
        check(title == "MIC profile note", f"its title: a note ({title!r})")
        lead = b.text("#fmlead")
        check(b.js("$('fmsec').querySelector('h2').nextElementSibling===$('fmlead')")
              and "note" in lead and "does not select or load" in lead and "sends the radio nothing" in lead,
              f"...and its first words, before the warning and the choice: a note, no profile selected, loaded "
              f"or sent ({lead!r})")
        opts = b.js("[...$('fmwhich').options].map(o=>o.textContent)")
        check(all("note" in o.lower() for o in opts) and b.text("#fmsave") == "Save note",
              f"the choice and its button say note: {opts!r}, {b.text('#fmsave')!r}")
        check(b.js("$('fmwhich').value===''&&$('fmwhich').selectedOptions[0].textContent.startsWith('No note')"),
              f"no note at first, the radio's default: {b.js('$(\"fmwhich\").selectedOptions[0].textContent')!r}")
        check(not b.js(NAMEBOX), "...no name box for it")
        warn = b.text("#fmwarn")
        check("VOX" in warn and "key" in warn and "DAX" in warn and "does not" in warn
              and not any(w in warn.lower() for w in ("interlock", "prevent", "protect", "safe")),
              f"the warning: a profile can turn VOX on, and VOX keys the radio; the knob does not stop it: {warn!r}")
        check(b.js("getComputedStyle($('fmwarn')).display!=='none'&&$('fmwarn').classList.contains('warn')"),
              "...shown, as a warning")
        sec = b.text("#fmsec")
        check(b.js("$('fmsec').querySelectorAll('input,select,textarea').length===2") and "Transmit profile" not in sec
              and "Save and load" not in sec, "the MIC profile alone: no transmit or global profile, nothing loaded")
        check("sends the radio nothing" in sec and "does not load" in sec,
              "the page says the knob loads nothing and sends the radio nothing about it")
        b.js(FETCHES)
        b.js("$('fmwhich').value='named';$('fmwhich').dispatchEvent(new Event('change'))")
        check(b.js(NAMEBOX), "a profile by name: its box")
        msg = mic_save(b)
        check(msg and "name" in msg and k.mic() == "", f"...none typed: asked for, nothing sent ({msg!r})")
        check(fetched(b) == [], "...no request made")
        b.js("$('fmname').value='VFO-Knob';$('fmname').dispatchEvent(new Event('input'))")
        msg = mic_save(b)
        check(msg and msg.startswith("Note saved: VFO-Knob.") and "Nothing is loaded or sent" in msg
              and k.mic() == "VFO-Knob", f"VFO-Knob saved, as a note: {msg!r}")
        calls = fetched(b)
        check(calls == [["POST", URL, "mic=VFO-Knob"]], f"...its own request, and no other: {calls}")
        check(b.go("/config", "!$('fmsec').hidden&&$('fmwhich').value==='named'"), "a reload")
        check(b.js("$('fmname').value") == "VFO-Knob" and b.js(NAMEBOX), "...the name there")
        b.js(FETCHES)
        b.js("$('fmname').value='Kn*ob'")
        msg = mic_save(b)
        check(msg and "Not a name" in msg and k.mic() == "VFO-Knob", f"Kn*ob refused, the name as it was: {msg!r}")
        check(b.js("$('fmmsg').style.color").startswith("var(--bad)"), "...said as an error")
        check(fetched(b) == [["POST", URL, "mic=Kn*ob"]], "...sent as typed, for the knob to refuse")
        b.js("$('fmname').value='VFO-Knob'")
        b.js("$('msg').textContent='';$('save').click()")
        saved = b.until("/Saved|[Nn]ot saved|failed/.test($('msg').textContent)&&$('msg').textContent", 20,
                        "the page's save")
        calls = fetched(b)
        posts = [c for c in calls if c[0] == "POST"]
        # /api/config's own mic= is the microphone's gain, a number: never the profile's name.
        form = urllib.parse.parse_qs(posts[0][2]) if posts else {}
        check(saved and saved.startswith("Saved") and [c[1] for c in posts] == ["/api/config"]
              and all(v.isdigit() for v in form.get("mic", [])) and "VFO-Knob" not in posts[0][2]
              and k.mic() == "VFO-Knob",
              f"the page's own Save: its settings alone, not the MIC profile ({saved!r}, {[c[:2] for c in calls]}, "
              f"mic={form.get('mic')})")
        b.js("$('fmwhich').value='';$('fmwhich').dispatchEvent(new Event('change'))")
        check(not b.js(NAMEBOX), "the radio's default: no name box")
        msg = mic_save(b)
        check(msg and msg.startswith("Note cleared") and k.mic() == "", f"...saved, the note cleared: {msg!r}")
        check(b.go("/config", "!$('fmsec').hidden&&$('fmwhich').value===''"), "...and so after a reload")
        # A refusal that is no JSON -- webcfg's 401, a login no longer good,
        # as the page gets it once a browser has given up asking: said as
        # such, nothing kept. (Headless Chromium asks for a login on a 401,
        # and waits: the page's fetch answered here instead.)
        b.js("window.__fetch0=window.fetch;window.fetch=()=>Promise.resolve(new Response('denied',{status:401}))")
        b.js("$('fmwhich').value='named';$('fmwhich').dispatchEvent(new Event('change'));$('fmname').value='Other'")
        msg = mic_save(b)
        b.js("window.fetch=window.__fetch0")
        check(msg == "Not saved (401)" and k.mic() == "", f"a refusal that is no JSON: said as such ({msg!r})")
        check(k.radio_calls() == [], f"the radio called for none of it: {k.radio_calls()}")
    finally:
        b.stop()
        k.stop()
        shutil.rmtree(d, ignore_errors=True)


def case_other():
    if not ARGS.other_host:
        print("  (no --other-host: skipped)")
        return
    d = tempfile.mkdtemp(prefix="flex-web-other-")
    k = Knob(os.path.join(d, "nvs"), host=ARGS.other_host)
    b = ow.Browser(k)
    try:
        check(b.go("/config", "document.readyState==='complete'&&typeof RIGS!=='undefined'&&RIGS&&RIGS.length>=1"),
              "another firmware's page (OpenWebRX)")
        b.js("new Promise(r=>setTimeout(r,1500))")
        check(b.js("!!$('fmsec')&&$('fmsec').hidden"), "...no MIC profile")
        asked = b.js("performance.getEntriesByType('resource').map(e=>new URL(e.name).pathname)")
        check(URL not in asked and "/api/config" in asked, f".../api/flexprofile never asked for: {asked}")
        st, _, _ = k.req(URL)
        check(st == 404, f"...nor served there ({st})")
    finally:
        b.stop()
        k.stop()
        shutil.rmtree(d, ignore_errors=True)


CASES = ["api", "page", "other"]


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
    ow.ARGS = ARGS
    only = [c for c in ARGS.only.split(",") if c] or CASES
    for c in only:
        if c != "api" and not ARGS.chromium:
            print(f"{c}: no Chromium to drive the page: skipped")
            continue
        print(f"{c}:", flush=True)
        globals()["case_" + c]()
    print(f"{len(FAILS)} failed" if FAILS else "all passed")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
