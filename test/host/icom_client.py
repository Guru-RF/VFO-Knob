#!/usr/bin/env python3
"""The icom firmware's client on the PC (icom_host: components/icom_client on
vfo_core's PTT and tuning) against stand-in radios (tools/mock_icom.py): the
overs above all -- what goes out for a key and an unkey, the microphone's way
to the radio, and that the radio is never left on the air.

 The radios
  mk2         an IC-7300MK2: known by its name, 48 kHz asked for and granted
              both ways, the dial both ways, its squelch; two overs: one key,
              one unkey, the microphone as 682 and 278 samples every 20 ms,
              silence until the radio confirms, nothing outside an over; its
              modulation inputs read and never set, no relay moved
  ic7300      the IC-7300 without MK2, as behind wfview's server: 24 kHz, 480
              samples, no squelch, no modulation input even read
  ic705       an IC-705: its modulation inputs on the network for the over,
              and put back
  receiver    an IC-R8600: nothing keyed, whatever is pressed
  sub         an IC-7610 on its SUB: not keyed; on its MAIN: keyed
  own         Transmit with the radio's own microphone: keyed, no audio sent

 A key that goes astray
  idleread    a question asked before the key and answered after it: its RX is
              no refusal of the key
  slow        a radio that says RX for 0.2 s after the key: no refusal either
  late        ...for a whole second: given up, and unkeyed
  refuse      a radio that stays on receive: refused, and on air at the next
  noanswer    no word on the key at all: given up after 1.5 s, and unkeyed
  lostkey     the key lost and asked for again at once: the over goes on
  stalekey    ...asked for after the operator has let go: not keyed by it
  lostunkey   the unkey lost: said again until it holds; asked for again in
              the next over, it does not end that one
  quick       a short press, its unkey lost and never asked for, the RX of an
              earlier question taken for its end: unkeyed all the same
  ladder      no unkey arrives at all: the knob logs out, which ends the over

 A session that goes
  fresh       a press as the session starts: refused, and not kept for later
  reconnect   the radio ends the session between overs: back by itself, at the
              same rate; a press meanwhile is refused and not kept
  dropped     ...and during one, a radio that keeps its transmitter on without
              a client: the microphone off, the radio unkeyed when it is back
  restart     the knob restarts during an over (an update, a setting): the
              unkey first, before it logs out
  silent      ...or leaves as the radio's audio is gone: the same
  unheard     the radio no longer heard, though it hears the knob: unkeyed
  linkloss    the network gone during an over, the knob restarted by the PTT's
              ladder, the radio still on the air when they meet again: unkeyed
  address     ...the knob sent to another radio meanwhile: that one, on the air
              by its own microphone, is left alone, and its RX is not the
              first's, which is unkeyed when the knob is back. Another address,
  port        another port at the same,
  civ         another CI-V address at the same port
  full        four radios owed their unkey, as many as the knob lists: a fifth is
              not keyed, and none of the four forgotten
  hand        the radio's own microphone keyed, a moment after an over too:
              shown, never unkeyed

  icom_client.py --host BIN --mock tools/mock_icom.py [--only a,b] [-v]

What no test here says: what a real radio does. Whether it asks for a lost
packet, how soon it says TX, and what becomes of a key whose client is gone
are the mock's options. Loopback only."""
import argparse
import importlib.util
import os
import re
import struct
import subprocess
import sys
import tempfile
import threading
import time

ARGS = MOCK = None
FAILS = []


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what, flush=True)
    if not cond:
        FAILS.append(what)
    return cond


def fields(line):
    """k=v and k="v w"."""
    return {m[1]: m[2] if m[2] is not None else m[3] for m in re.finditer(r'(\w+)=(?:"([^"]*)"|(\S+))', line)}


class Knob:
    """icom_host with its settings and RTC memory; started again when it
    restarts itself, as the knob is."""

    def __init__(self, radio, tmp):
        self.radio = radio
        self.env = dict(os.environ, SHIM_NVS=os.path.join(tmp, "nvs"), SHIM_RTC=os.path.join(tmp, "rtc"),
                        UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")
        self.lines, self.ptt = [], []       # ptt: (the radio's clock, @PTT's fields)
        self.cv = threading.Condition()
        self.boots, self.over = 0, False
        self._boot()

    def _boot(self):
        self.p = subprocess.Popen([ARGS.host, self.radio.bind, str(self.radio.port)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True, env=self.env, bufsize=1)
        threading.Thread(target=self._read, args=(self.p,), daemon=True).start()
        self.boots += 1

    def _read(self, p):
        for line in p.stdout:
            line = line.rstrip()
            if ARGS.verbose:
                print("   | " + line, flush=True)
            with self.cv:
                self.lines.append(line)
                if line.startswith("@PTT"):
                    self.ptt.append((self.radio.now(), fields(line)))
                self.cv.notify_all()
        if p.wait() == 7 and not self.over:
            self._boot()

    def say(self, cmd):
        try:
            self.p.stdin.write(cmd + "\n")
            self.p.stdin.flush()
        except OSError:
            pass                            # it is restarting

    def ask(self, cmd, tag):
        n = len(self.lines)
        self.say(cmd)
        with self.cv:
            self.cv.wait_for(lambda: any(x.startswith(tag) for x in self.lines[n:]), 5)
            return fields(next((x for x in self.lines[n:] if x.startswith(tag)), ""))

    def state(self):
        return self.ask("state", "@STATE")

    def now(self):
        with self.cv:
            return self.ptt[-1][1] if self.ptt else {}

    def until(self, timeout, **want):
        """Until @PTT says all of `want`, each a value or several: whether it did."""
        with self.cv:
            return self.cv.wait_for(lambda: self.ptt and all(self.ptt[-1][1][k] in (v if isinstance(v, tuple) else (v,))
                                                             for k, v in want.items()), timeout)

    def ready(self, timeout=10):
        """Until it would take a key: the session up, and half a second old."""
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if self.state().get("may_key") == "1":
                return True
            time.sleep(0.05)
        return False

    def sent_to(self, radio):
        """Restarted with that radio chosen: whether it has a session there."""
        self.radio, n = radio, radio.sessions
        self.say("restart")
        return radio.wait(lambda r: r.sessions > n, 8)

    def back(self, timeout=12):
        """...in a session after the first."""
        return self.radio.wait(lambda r: r.sessions > 1, timeout) and self.ready()

    def key(self, how="key"):
        """A press: on the air within 1.4 s, the microphone with it -- before
        the knob would give the key up."""
        self.say(how)
        return self.until(1.4, state="ON", tx="1", mic="1")

    def unkey(self, how="unkey"):
        self.say(how)
        return self.until(2, state="IDLE", tx="0", mic="0")

    def refused(self):
        return int(self.now().get("refused", 0))

    def stop(self):
        self.over = True
        self.say("quit")
        try:
            self.p.wait(3)
        except subprocess.TimeoutExpired:
            self.p.kill()
        bad = [x for x in self.lines if "runtime error" in x or "Sanitizer" in x]
        check(not bad, "nothing from the sanitizers" + "".join("\n         " + x for x in bad[:4]))


def quiet(r, seconds, on=False):
    """The radio stays as it is said to be for that long."""
    return not r.wait(lambda r: r.on_air() != on, seconds)


def writes(r, prefix, length):
    return [e[2] for e in r.log if e[1] == "civ" and e[2].startswith(prefix) and len(e[2]) == length]


def mic(k):
    """icom_host.c's microphone, sample k of an over."""
    return (k * 7919 + 1234) % 30001 - 15000


def uplink(r, session, overs):
    """All a session's transmit audio, packet by packet, as the radio had it:
    `overs` overs, the header's lengths and numbers, the sizes by turns, the
    rate, silence and then the microphone from its first sample on."""
    split, bad, runs = r.split, [], []
    for i, (at, d) in enumerate((at, d) for s, at, d in r.uplink if s == session):
        got = struct.unpack_from("<IHH", d) + struct.unpack_from("<H", d, 16) + struct.unpack_from(">HHH", d, 18)
        want = (len(d), 0, i + 1 & 0xFFFF, 0x80, i & 0xFFFF, 0, len(d) - 24)
        if got != want:
            bad.append("packet %d: %s, not %s" % (i, got, want))
        if not runs or at - runs[-1][-1][0] > 0.3:
            runs.append([])
        runs[-1].append((at, struct.unpack("<%dh" % ((len(d) - 24) // 2), d[24:])))
    check(not bad, "session %d: lengths, stream and audio numbers right in all %d packets%s"
          % (session, sum(map(len, runs)), "".join("\n         " + b for b in bad[:3])))
    check(len(runs) == overs, "...in %d over%s (%d)" % (overs, "s" * (overs != 1), len(runs)))
    for run in runs:
        sizes = [len(p) for _, p in run]
        frames = len(sizes) // len(split)
        y = [v for _, p in run for v in p]
        took = run[-1][0] - run[0][0] + 0.02
        ok = sizes == list(split) * frames and abs(took - len(y) / r.rate) < 0.12
        check(ok, "%s samples by turns, %d times in %.2f s: %d Hz" % ("+".join(map(str, split)), frames, took, r.rate))
        if r.rate == 48000:
            x = y[1::2]
            half = [int((a + b) / 2) for a, b in zip([0] + x, x)]
            check(y[0::2] == half, "...the 24 kHz microphone, a sample between each two")
        else:
            x = y
        quiet_n = 0
        while quiet_n < len(x) and not any(x[quiet_n:quiet_n + 480]):
            quiet_n += 480
        said = x[quiet_n:]
        check(len(said) >= 4800 and said == [mic(k) for k in range(len(said))],
              "...%d ms of silence, then %d ms of the microphone whole and in order" % (quiet_n / 24, len(said) / 24))
    ends = [(e[0], e[2]) for e in r.log if e[1] == "tx"]
    stray = [at for run in runs for at, p in run if any(p) and
             not any(on <= at <= next((t for t, w in ends if w == "off" and t > on), 1e9) + 0.1
                     for on, w in ends if w == "on")]
    check(not stray, "...none of the microphone with the radio on receive (%d packets)" % len(stray))


def pitch(k):
    """The 1 kHz the radio sends, as heard on the knob."""
    k.ask("pitch", "@PITCH")
    time.sleep(0.5)
    p = k.ask("pitch", "@PITCH")
    check(abs(float(p["hz"]) - 1000) < 20 and int(p["samples"]) > 9000,
          "the radio's 1 kHz heard at %s Hz (%s samples in half a second)" % (p["hz"], p["samples"]))


# ---------------------------------------------------------------- the radios

def mk2(r, k):
    check(k.ready(), "a session, ready to key")
    st = k.state()
    check(st["model"] == "IC-7300MK2" and st["max_w"] == "100" and st["rx_only"] == "0" and st["n_rx"] == "1",
          "an IC-7300MK2, 100 W, with a transmitter")
    check([e[2:] for e in r.log if e[1] == "ask"] == [(48000, 48000, True)],
          "asked once for its streams: 48 kHz both ways, and granted")
    pitch(k)
    k.say("tune 7074000")
    check(r.wait(lambda r: r.freq == 7074000, 1), "tuned from the knob")
    r.freq = 7100000
    time.sleep(2.6)
    check(k.state()["f"] == "7100000", "tuned at the radio, and followed")
    check(st["has_squelch"] == "1" and k.state()["have_squelch"] == "1", "its squelch offered, and read")
    k.say("squelch 30")
    check(r.wait(lambda r: r.levels[3] == 76, 1), "...set from the knob: 30 % is 76 of 255")

    check(k.key(), "a press: on the air, confirmed")
    time.sleep(1.6)
    check(k.unkey(), "let go: on receive, confirmed")
    time.sleep(0.6)
    check(k.key("toggle"), "a tap: on the air")
    time.sleep(0.5)
    check(k.unkey("toggle"), "a tap: on receive")
    check(quiet(r, 1.2), "...and it stays there")
    check(len(r.done(MOCK.KEY)) == 2 and [e[2:] for e in r.log if e[1] == "tx"]
          == [("on", "key"), ("off", "unkey")] * 2, "one 1C 00 01 an over, each ended by its 1C 00 00")
    uplink(r, 1, 2)
    st = k.state()
    check(st["failed"] == "0" and st["closes"] == "0" and k.refused() == 0 and k.boots == 1,
          "one session throughout, nothing refused")
    check(writes(r, b"\x1a\x05\x00\x84", 4) and writes(r, b"\x1a\x05\x00\x85", 4) and not writes(r, b"\x1a\x05", 5),
          "DATA OFF MOD and DATA MOD read, never set: the operator's")
    moved = [e[2].hex(" ") for e in r.log if e[1] == "civ" and
             (e[2][:2] in (b"\x1c\x01", b"\x1a\x00") or e[2][0] in (0x07, 0x08, 0x12, 0x18))]
    check(not moved, "no tuner, antenna, receiver, memory or standby command (%s)" % ", ".join(moved[:3]))


def ic7300(r, k):
    check(k.ready(), "a session, ready to key")
    st = k.state()
    check(st["model"] == "IC-7300" and [e[2:] for e in r.log if e[1] == "ask"] == [(24000, 24000, True)],
          "an IC-7300: 24 kHz both ways")
    pitch(k)
    k.say("squelch 30")
    check(k.key(), "a press: on the air, confirmed")
    time.sleep(0.8)
    check(k.unkey(), "let go: on receive, confirmed")
    uplink(r, 1, 1)
    check(st["has_squelch"] == "0" and not writes(r, b"\x14\x03", 2) and not writes(r, b"\x14\x03", 4),
          "no squelch: not offered, not asked for, not set")
    check(not any(e[1] == "civ" and e[2][:2] == b"\x1a\x05" for e in r.log),
          "the MK2's modulation-input numbers neither read nor set: they are other settings here")


def ic705(r, k):
    check(k.ready(), "a session, ready to key")
    time.sleep(0.3)
    check(k.key(), "a press: on the air, confirmed")
    check(r.modin == {0x0118: 3, 0x0119: 3}, "its modulation inputs on WLAN for the over")
    time.sleep(0.8)
    check(k.unkey(), "let go: on receive, confirmed")
    check(r.wait(lambda r: r.modin == {0x0118: 0, 0x0119: 0}, 2), "...and back to MIC")
    off = [e[0] for e in r.log if e[1] == "tx"][-1]
    back = [e[0] for e in r.log if e[1] == "civ" and e[2] == b"\x1a\x05\x01\x18\x00"]
    check(back and back[0] > off, "...once the radio was on receive, not before")
    uplink(r, 1, 1)


def receiver(r, k):
    check(k.until(5, link="READY"), "a session")
    time.sleep(0.8)
    check(k.state()["rx_only"] == "1", "an IC-R8600: a receiver")
    for how in ("key", "toggle"):
        k.say(how)
        time.sleep(0.4)
    check(k.refused() == 2 and k.now()["state"] == "IDLE" and k.now()["mic"] == "0", "both presses refused")
    check(not any(e[1] == "civ" and e[2][0] == 0x1C for e in r.log) and not r.uplink,
          "no 1C of any kind sent, and no audio")


def sub(r, k):
    r.sub = 1
    check(k.until(5, link="READY"), "a session")
    time.sleep(0.8)
    k.say("key")
    time.sleep(0.5)
    check(k.state()["rx"] == "1" and k.refused() == 1 and not r.done(MOCK.KEY), "on SUB: refused, nothing sent")
    r.sub = 0
    check(k.ready(), "on MAIN: ready to key")
    check(not r.done(MOCK.KEY), "...and the press before is not kept")
    check(k.key() and k.unkey(), "a press there: on the air, and back")


def own(r, k):
    k.say("mic radio")
    check(k.ready(), "a session, ready to key")
    k.say("key")
    check(k.until(1.4, state="ON", tx="1"), "a press: on the air, confirmed")
    time.sleep(0.6)
    check(k.now()["mic"] == "0" and not r.uplink, "the knob's microphone off, and no audio sent")
    check(k.unkey(), "let go: on receive, confirmed")


# ----------------------------------------------------- a key that goes astray

def on_and_off(r, k, how=""):
    """After a press that met with trouble: one ordinary over all the same."""
    check(k.until(1.4, state="ON", tx="1", mic="1"), "on the air, and the knob knows it is its own" + how)
    check(k.refused() == 0, "nothing refused")
    time.sleep(0.4)
    check(k.unkey() and not r.on_air(), "let go: on receive")
    check(len([e for e in r.log if e[1:3] == ("tx", "on")]) == 1 and quiet(r, 1), "one over, and it stays off the air")
    uplink(r, 1, 1)


def idleread(r, k):
    r.latency = 0.25
    check(k.ready(), "a session, its answers a quarter of a second late")
    n = len(r.done(MOCK.ASK_TX))
    r.wait(lambda r: len(r.done(MOCK.ASK_TX)) > n, 2)
    k.say("key")                                # with that question's RX still to come
    on_and_off(r, k)


def slow(r, k):
    r.late_tx = 0.2
    check(k.ready(), "a session")
    k.say("key")
    on_and_off(r, k)


def late(r, k):
    r.late_tx = 1.0
    check(k.ready(), "a session")
    k.say("key")
    check(k.until(2, state="IDLE", refused="1"), "a second of RX after the key: given up")
    check(r.wait(lambda r: not r.on_air(), 0.3), "...and unkeyed: it was on the air")
    check(quiet(r, 1.2) and all(p["mic"] == "0" for _, p in k.ptt), "it stays on receive, the microphone never on")


def refuse(r, k):
    r.refuse_tx = True
    check(k.ready(), "a session")
    k.say("key")
    check(k.until(1.4, state="IDLE", refused="1"), "a radio that stays on receive: refused")
    time.sleep(0.5)
    check(len(r.done(MOCK.KEY)) == 1 and all(p["mic"] == "0" for _, p in k.ptt), "one key, the microphone never on")
    r.refuse_tx = False
    check(k.key() and k.unkey() and k.refused() == 1, "the next press: on the air, and back")


def noanswer(r, k):
    check(k.ready(), "a session")
    r.latency = 30                              # what it has to say never comes
    k.say("key")
    check(k.until(2.5, state="RELEASING", refused="1"), "no word on the key: given up")
    check(r.wait(lambda r: not r.on_air() and r.done(MOCK.UNKEY), 1), "...and unkeyed")
    r.latency = 0
    check(k.until(2, state="IDLE", tx="0"), "its answers back: on receive")
    check(quiet(r, 1), "...and it stays there")


def lostkey(r, k):
    check(k.ready(), "a session")
    r.lose(MOCK.KEY)
    k.say("key")
    check(r.wait(lambda r: any(e[1] == "again" for e in r.log), 1), "the key lost, and asked for again")
    on_and_off(r, k)


def stalekey(r, k):
    r.ask_after = 60                            # when it is told to
    check(k.ready(), "a session")
    r.lose(MOCK.KEY)
    k.say("key")
    time.sleep(0.1)
    k.say("unkey")
    k.until(1, state=("RELEASING", "IDLE"))
    r.ask()
    check(r.wait(lambda r: any(e[1] == "again" for e in r.log), 1), "the key lost, and asked for once it was let go")
    check(quiet(r, 0.8) and not r.done(MOCK.KEY), "...the radio is not keyed by it")
    check(len([e for e in r.log if e[1] == "again"]) == 1, "...and has no need to ask again")
    check(k.until(1, state="IDLE", tx="0", mic="0"), "the knob on receive")
    check(k.key() and k.unkey() and not r.on_air(), "the next press: on the air, and back")


def lostunkey(r, k):
    check(k.ready(), "a session")
    check(k.key(), "on the air")
    time.sleep(0.6)
    r.ask_after = 60
    r.lose(MOCK.UNKEY)
    t = r.now()
    check(k.unkey() and not r.on_air(), "the unkey lost: said again, on receive after %.2f s" % (r.now() - t))
    check(k.key(), "on the air again")
    r.ask()
    check(r.wait(lambda r: any(e[1] == "again" for e in r.log), 1), "the old unkey asked for again")
    check(quiet(r, 0.6, on=True) and k.now()["state"] == "ON", "...and this over goes on")
    check(k.unkey() and not r.on_air(), "let go: on receive")


def quick(r, k):
    r.latency, r.ask_after = 0.25, 60
    check(k.ready(), "a session, its answers a quarter of a second late")
    r.lose(MOCK.UNKEY)
    n = len(r.done(MOCK.ASK_TX))
    r.wait(lambda r: len(r.done(MOCK.ASK_TX)) > n, 2)
    k.say("key")
    time.sleep(0.12)
    k.say("unkey")
    check(r.wait(lambda r: any(e[1] == "lost" for e in r.log), 1) and r.on_air(), "a short press, its unkey lost")
    check(r.wait(lambda r: not r.on_air(), 1), "unkeyed within a second all the same")
    check(quiet(r, 1.2) and k.until(1, state="IDLE", tx="0", mic="0"), "...and it stays there, the knob too")
    check(k.key() and k.unkey(), "the next press: on the air, and back")


def ladder(r, k):
    r.ask_after = 60
    check(k.ready() and k.key(), "a session, on the air")
    time.sleep(0.6)
    r.lose(MOCK.UNKEY, 1000)
    t = r.now()
    k.say("unkey")
    check(r.wait(lambda r: any(e[1] == "gone" for e in r.log), 5), "let go, and no unkey arrives: the knob logs out")
    check(r.uplink[-1][1] - t < 0.2, "...having sent no audio since it was let go")
    said = len([e for e in r.log if e[1] == "lost"])
    check(not r.on_air() and said > 10, "...which ends the over, %.1f s after that (%d unkeys said)"
          % (r.now() - t, said))
    r._lose.clear()
    t = r.now()
    check(k.back() and quiet(r, 1.2) and not r.done(MOCK.KEY, t), "back by itself, nothing keyed")
    check(k.key() and k.unkey(), "a press then: on the air, and back")


# ------------------------------------------------------- a session that goes

def fresh(r, k):
    check(k.until(5, link="READY"), "a session")
    k.say("key")
    check(k.until(1, refused="1", state="IDLE"), "a press at once: refused")
    check(k.ready() and quiet(r, 1.5) and not r.done(MOCK.KEY), "...and not kept for when it is ready")
    check(k.key() and k.unkey(), "a press then: on the air, and back")


def reconnect(r, k):
    check(k.ready() and k.key(), "a session, and an over")
    time.sleep(0.6)
    check(k.unkey(), "...ended")
    time.sleep(0.6)
    r.disconnect()
    check(k.until(2, link="DOWN"), "the radio ends the session")
    k.say("key")
    check(k.until(0.5, refused="1"), "a press meanwhile: refused")
    k.say("toggle")
    check(k.until(0.5, refused="2"), "...and a tap")
    check(k.back(), "back by itself")
    t = [e[0] for e in r.log if e[1] == "session"][-1]
    check(r.sessions == 2 and [e[2:] for e in r.log if e[1] == "ask"] == [(r.rate, r.rate, True)] * 2,
          "a second session, at %d kHz again" % (r.rate / 1000))
    check(quiet(r, 1.5) and not r.done(MOCK.KEY, t) and not [1 for s, _, _ in r.uplink if s == 2],
          "nothing keyed by itself, no audio left over")
    pitch(k)
    check(k.key(), "a press: on the air")
    time.sleep(0.6)
    check(k.unkey(), "...and back")
    uplink(r, 1, 1)
    uplink(r, 2, 1)


def dropped(r, k):
    r.keep_tx = True                            # as behind wfview's server
    check(k.ready() and k.key(), "a session, on the air")
    time.sleep(0.6)
    r.disconnect()
    check(k.until(2, mic="0", tx="0"), "the radio ends the session: the microphone off")
    t = r.now()
    check(r.on_air() and r.wait(lambda r: r.sessions == 2, 12), "back by itself, the radio still on the air")
    check(r.wait(lambda r: not r.on_air(), 1), "...and unkeyed")
    check(k.ready(), "ready to key")
    check(quiet(r, 1.2) and not r.done(MOCK.KEY, t) and not [1 for s, _, _ in r.uplink if s > 1],
          "nothing keyed by itself, no audio left over")
    check(k.key() and k.unkey(), "a press then: on the air, and back")


def restart(r, k):
    r.keep_tx, r.civ_lag = True, 0.02           # its goodbye read before its CI-V
    check(k.ready() and k.key(), "a session, on the air")
    time.sleep(0.6)
    k.say("restart")
    check(r.wait(lambda r: any(e[1] == "gone" for e in r.log), 3), "the knob restarts: it logs out")
    check(not r.on_air(), "...the radio unkeyed first")
    t = r.now()
    check(k.back() and quiet(r, 1.2) and not r.done(MOCK.KEY, t), "back, and nothing keyed by itself")
    check(k.key() and k.unkey(), "a press then: on the air, and back")


def silent(r, k):
    r.keep_tx, r.civ_lag = True, 0.02
    check(k.ready() and k.key(), "a session, on the air")
    time.sleep(0.6)
    r.audio = False
    check(r.wait(lambda r: any(e[1] == "gone" for e in r.log), 8), "its audio gone for 5 s: the knob leaves")
    check(not r.on_air(), "...the radio unkeyed first")
    check(k.until(1, mic="0"), "the microphone off")


def unheard(r, k):
    r.keep_tx = True
    check(k.ready() and k.key(), "a session, on the air")
    time.sleep(0.6)
    r.mute = True
    t = r.now()
    check(r.wait(lambda r: not r.on_air(), 7), "nothing heard of the radio: unkeyed after %.1f s" % (r.now() - t))
    r.mute = False
    check(k.back() and quiet(r, 1.2) and len(r.done(MOCK.KEY)) == 1, "back by itself, nothing keyed")
    check(k.key() and k.unkey(), "a press then: on the air, and back")


def linkloss(r, k):
    r.keep_tx, r.stale_s = True, 3
    check(k.ready() and k.key(), "a session, on the air")
    time.sleep(0.6)
    r.deaf = True
    check(k.until(7, state="RELEASING", mic="0"), "the network gone: given up after 5 s, the microphone off")
    end = time.monotonic() + 4
    while k.boots == 1 and time.monotonic() < end:
        time.sleep(0.05)
    check(k.boots == 2, "the ladder's last rung: the knob restarted")
    check(r.on_air(), "the radio still on the air, all the time: nothing reaches it")
    r.deaf = False
    t = r.now()
    check(r.wait(lambda r: r.sessions == 2, 8), "the network back: a session again")
    check(r.wait(lambda r: not r.on_air(), 1), "...and the radio unkeyed")
    check(k.ready() and quiet(r, 1.2) and not r.done(MOCK.KEY, t), "nothing keyed by itself")
    unkeys = len(r.done(MOCK.UNKEY, t))
    time.sleep(1.2)
    check(k.now()["state"] == "IDLE" and len(r.done(MOCK.UNKEY, t)) == unkeys, "...and no unkey after the radio's RX")
    check(k.key() and k.unkey(), "a press then: on the air, and back")


def elsewhere(r, k, go, back):
    """Keyed, the network gone, the knob sent to another radio: r is owed its
    unkey. That radio, go() is it, by hand and by the knob; then back to r."""
    r.keep_tx = True
    check(k.ready() and k.key(), "a session, on the air")
    r.deaf = True
    k.say("restart")
    end = time.monotonic() + 3
    while k.boots < 2 and time.monotonic() < end:
        time.sleep(0.01)
    two = go()
    two.hand(True)
    check(k.sent_to(two) and k.until(2, link="READY", tx="1", state="IDLE"),
          "restarted, and sent to %s, CI-V %02X, at %s:%d, which is on the air"
          % (two.model, two.civ_addr, "another address" if two.bind != r.bind else "the same address",
             two.port))
    t = two.now()
    time.sleep(1)
    check(two.on_air() and not two.done(MOCK.UNKEY), "...by its own microphone: left alone")
    two.hand(False)
    check(k.until(1.5, tx="0"), "...and let go there: its RX heard")
    check(k.ready() and k.key() and k.unkey(), "an over there, and back")
    time.sleep(1.2)
    back(two)
    check(k.sent_to(r), "back to the first, CI-V %02X at port %d" % (r.civ_addr, r.port))
    check(r.wait(lambda r: not r.on_air(), 1), "...still on the air, still owed its unkey: unkeyed")
    check(k.ready() and k.key() and k.unkey(), "a press then: on the air, and back")


def address(r, k):
    def go():
        return MOCK.Radio(r.model, r.port, "127.0.0.2")

    def back(two):
        two.stop()
        r.deaf = False
    elsewhere(r, k, go, back)


def port(r, k):
    def go():
        return MOCK.Radio(r.model, 0, r.bind)

    def back(two):
        two.stop()
        r.deaf = False
    elsewhere(r, k, go, back)


def civ(r, k):
    mine, kept = r.model, []

    def go():
        kept.append(r.keyed)
        r.keyed = None                          # the other's transmitter
        r.be("IC-7300")
        r.deaf = False
        return r

    def back(two):
        r.deaf = True
        time.sleep(0.05)
        r.be(mine)
        r.keyed = kept[0]
        r.log.clear()
        r.deaf = False
    elsewhere(r, k, go, back)


def full(r, k):
    owed = [r] + [MOCK.Radio(r.model) for _ in range(3)]
    for i, x in enumerate(owed):
        x.keep_tx = True
        check((x is r or k.sent_to(x)) and k.ready() and k.key(), "radio %d: on the air" % (i + 1))
        x.deaf = True
    fifth = MOCK.Radio(r.model)
    check(k.sent_to(fifth) and k.until(2, link="READY"), "the network of each gone in turn; the knob at a fifth")
    time.sleep(0.7)
    k.say("key")
    check(k.until(1, state="IDLE", refused="1") and not fifth.done(MOCK.KEY) and k.state()["why"] == "OTHERS KEYED",
          "a press there: refused, nothing sent, and it says why")
    for i, x in enumerate(owed):
        x.deaf = False
        check(x.on_air() and k.sent_to(x) and x.wait(lambda x: not x.on_air(), 1) and k.ready(),
              "back at radio %d: still on the air, unkeyed" % (i + 1))
    check(k.sent_to(fifth) and k.ready() and k.key() and k.unkey(), "the fifth then: on the air, and back")
    for x in owed[1:] + [fifth]:
        x.stop()


def hand(r, k):
    check(k.ready(), "a session")
    for over in 0.6, 0.1:
        check(k.key(), "an over")
        time.sleep(over)
        check(k.unkey(), "...ended after %g s" % over)
        time.sleep(0.8)
        t = r.now()
        r.hand(True)
        check(k.until(1.5, tx="1", state="IDLE"), "the radio's own microphone keyed: shown, as not the knob's")
        time.sleep(1.2)
        check(r.on_air() and not r.done(MOCK.UNKEY, t) and not r.done(MOCK.KEY, t), "...and left alone")
        r.hand(False)
        check(k.until(1.5, tx="0"), "...and gone")
    check(k.key() and k.unkey(), "a press then: on the air, and back")


SCENARIOS = {f.__name__: (f, m) for f, m in (
    (mk2, "IC-7300MK2"), (ic7300, "IC-7300"), (ic705, "IC-705"), (receiver, "IC-R8600"), (sub, "IC-7610"),
    (own, "IC-7300MK2"),
    *((f, "IC-7300MK2") for f in (idleread, slow, late, refuse, noanswer, lostkey, stalekey, lostunkey, quick,
                                  ladder, fresh, reconnect, dropped, restart, silent, unheard, linkloss,
                                  address, port, civ, full, hand)))}


def one(name):
    fn, model = SCENARIOS[name]
    r = MOCK.Radio(ARGS.model or model)
    with tempfile.TemporaryDirectory(prefix="icom-") as tmp:
        k = Knob(r, tmp)
        try:
            fn(r, k)
        finally:
            k.stop()
            r.stop()
    if FAILS and not ARGS.verbose:
        print("  what the radio saw:")
        for e in [e for e in r.log if e[1] != "civ" or len(e[2]) > 2][-40:]:
            print("   | %7.3f %s" % (e[0], " ".join(x.hex(" ") if isinstance(x, bytes) else str(x) for x in e[1:])))
        print("  what the knob said:")
        for x in [x for x in k.lines if not x.startswith("@STATE")][-40:]:
            print("   | " + x)


def main():
    global ARGS, MOCK
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", required=True)
    ap.add_argument("--mock", required=True)
    ap.add_argument("--only")
    ap.add_argument("--model", help="another radio for the scenarios asked for")
    ap.add_argument("-v", "--verbose", action="store_true")
    ap.add_argument("--one", help=argparse.SUPPRESS)
    ARGS = ap.parse_args()
    if ARGS.one:
        spec = importlib.util.spec_from_file_location("mock_icom", ARGS.mock)
        MOCK = importlib.util.module_from_spec(spec)
        sys.dont_write_bytecode = True
        spec.loader.exec_module(MOCK)
        one(ARGS.one)
        return 1 if FAILS else 0
    # Each a process of its own, all at once: they wait most of the time.
    names = ARGS.only.split(",") if ARGS.only else list(SCENARIOS)
    more = ["--host", ARGS.host, "--mock", ARGS.mock] + (["-v"] if ARGS.verbose else [])
    more += ["--model", ARGS.model] if ARGS.model else []
    runs = [(n, subprocess.Popen([sys.executable, "-I", os.path.abspath(__file__), "--one", n, *more],
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)) for n in names]
    failed = []
    for name, p in runs:
        out = p.communicate()[0]
        print("-- %s: %s\n%s" % (name, "ok" if p.returncode == 0 else "FAILED", out), end="", flush=True)
        if p.returncode:
            failed.append(name)
    print("%d of %d scenarios failed%s" % (len(failed), len(runs), ": " + ", ".join(failed) if failed else ""))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
