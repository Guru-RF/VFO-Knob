#!/usr/bin/env python3
"""AIS Radar's stream (ais_host: components/ais_client/ais_ws.c with
vfo_core ais.c, as the firmware builds them) against tools/mock_aisstream.py,
which answers as Open Waters' /v0/stream does: the upgrade with
permessage-deflate or without, the server's context kept or not, fragments,
text frames, pings, a subscription changed halfway and confirmed again, an
AIS-SART among the ships, a token of 1023 characters, the User-Agent in
Open Waters' form, the widest box the knob asks for -- and each refusal: the
token, its streams in use, held, a box, HTTP 429 with its Retry-After;
a quiet sea that keeps the connection, a silent one given up. Each end
with the wait the client keeps after it. No token is ever printed.

  ais_stream.py --host build/ais_host --mock tools/mock_aisstream.py [-v]

Loopback only: the mock listens on 127.0.0.1."""
import argparse
import os
import re
import subprocess
import sys

ARGS = None
FAILS = []


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what, flush=True)
    if not cond:
        FAILS.append(what)


class Mock:
    def __init__(self, *flags):
        self.p = subprocess.Popen([sys.executable, "-I", ARGS.mock, "--port", "0", *flags],
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        line = self.p.stdout.readline()
        m = re.search(r"(ws://127\.0\.0\.1:\d+/v0/stream)", line or "")
        if not m:
            raise RuntimeError("the mock did not start: " + (line or "nothing"))
        self.url = m.group(1)

    def stop(self):
        self.p.terminate()
        try:
            out, _ = self.p.communicate(timeout=5)
        except subprocess.TimeoutExpired:
            self.p.kill()
            out, _ = self.p.communicate()
        return out.splitlines()


def host(url, seconds, *flags, key="test-key", env=None):
    env = dict(os.environ, AIS_KEY=key, **(env or {}))
    p = subprocess.run([ARGS.host, url, str(seconds), *flags], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       text=True, timeout=seconds + 60, env=env)
    if ARGS.verbose:
        print("\n".join("    " + l for l in p.stdout.splitlines()))
    return p.returncode, p.stdout


def total(out):
    m = re.search(r"in all: (\d+) messages \((\d+) of ships, (\d+) other, (\d+) not read\), (\d+) ships, "
                  r"(\d+) with a position;.*?(\d+) dropped", out)
    return {k: int(v) for k, v in zip(("msgs", "ship_msgs", "other", "bad", "ships", "pos", "dropped"),
                                       m.groups())} if m else None


def case(name, mock_flags, host_flags=(), seconds=6, key="test-key", env=None):
    print(name, flush=True)
    m = Mock(*mock_flags)
    try:
        rc, out = host(m.url, seconds, *host_flags, key=key, env=env)
    finally:
        log = m.stop()
    if ARGS.verbose:
        print("\n".join("    mock: " + l for l in log))
    return rc, out, log


def main():
    global ARGS
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", required=True)
    ap.add_argument("--mock", required=True)
    ap.add_argument("-v", "--verbose", action="store_true")
    ARGS = ap.parse_args()

    rc, out, log = case("deflate, pings, an AIS-SART, subscribed again halfway",
                        ("--ping", "1", "--sart", "--ships", "12"), ("--resub",), seconds=8)
    t = total(out)
    check(rc == 0, f"confirmed, ships with a position (exit {rc})")
    check("deflate" in out.split("\n", 1)[0], "the upgrade took permessage-deflate")
    check("confirmed: compression on" in out, "the confirmation says compression")
    check(bool(t) and t["bad"] == 0 and t["dropped"] == 0, "every message read, none dropped")
    check(bool(t) and t["ships"] >= 12 and t["pos"] >= 12, "every ship known, with its position")
    check(re.search(r"kinds:.* emergency 1", out) is not None, "the AIS-SART an emergency")
    check("subscribed again: sent" in out and any("subscribed again" in l for l in log),
          "the new box reached the stream")
    check("confirmed again" in out, "the new subscription confirmed, as Open Waters confirms every one")
    ua = [l for l in log if "user-agent" in l]
    check(bool(ua) and re.search(r"user-agent 'VFO-Knob-AIS/[^ ']+ \(https://github\.com/Guru-RF/VFO-Knob\)'$",
                                 ua[0]) is not None,
          "the User-Agent names the knob, its version and where it is from, as Open Waters asks")
    check(re.search(r"\(([\d.]+)x\)", out) is not None and float(re.search(r"\(([\d.]+)x\)", out).group(1)) > 1.2,
          "deflated on the wire")

    rc, out, _ = case("the stream uncompressed", ("--no-deflate",))
    t = total(out)
    check(rc == 0 and "uncompressed" in out.split("\n", 1)[0], f"no deflate offered back: plain frames (exit {rc})")
    check(bool(t) and t["bad"] == 0 and t["pos"] >= 8, "every ship read")

    rc, out, _ = case("deflate asked for not", (), ("--no-deflate",))
    check(rc == 0 and "uncompressed" in out.split("\n", 1)[0], f"the client's choice kept (exit {rc})")

    rc, out, log = case("the server's context kept, messages in fragments", ("--keep-context", "--fragment"))
    t = total(out)
    check(rc == 0 and "deflate" in out.split("\n", 1)[0], f"inflated across messages (exit {rc})")
    check(bool(t) and t["bad"] == 0 and t["dropped"] == 0 and t["pos"] >= 8, "every fragment joined, every ship read")

    rc, out, _ = case("text frames", ("--text",))
    check(rc == 0, f"read as the binary ones (exit {rc})")

    # Every character a token may have, in turn, after a head that is easy
    # to look for: 1023 of them, the most Open Waters' tokens have.
    chars = [chr(c) for c in range(0x21, 0x7F) if chr(c) not in '"\\']
    tok = "ak1.TEST-"
    while len(tok) < 1023:
        tok += chars[len(tok) % len(chars)]
    rc, out, log = case("a token of 1023 characters, every character a token may have",
                        ("--key", tok), seconds=4, key=tok)
    check(rc == 0, f"subscribed with it whole, ships came (exit {rc})")
    check("ak1.TEST-" not in out and not any("ak1.TEST-" in l for l in log), "the token never printed")
    rc, out, log = case("...one character short of it: refused", ("--key", tok), seconds=4, key=tok[:-1])
    check(rc == 2 and "error: Api Key Is Not Valid" in out, f"the token compared whole (exit {rc})")

    # The widest box the knob asks for: its longest range, 50 NM, made 1.25
    # times wider (BOX_WIDER, ais_client.c), where ais_box stops stretching
    # the longitudes -- from about 87.1 degrees to 89 the box keeps that
    # width, past 89 the pole cuts it. This harness widens AIS_NM by 1.2.
    rc, out, log = case("the widest box the knob asks for: 50 NM, 1.25 wider, at 88 degrees", (), seconds=4,
                        env={"AIS_LAT": "88", "AIS_NM": f"{50 * 1.25 / 1.2:.6f}"})
    area = [float(m.group(1)) for l in log for m in [re.search(r"([\d.]+) square degrees", l)] if m]
    check(rc == 0 and bool(area) and 86 <= area[0] <= 100,
          f"the widest, and one any token may have: {area[0] if area else '?'} square degrees (exit {rc})")

    rc, out, log = case("a token the stream refuses", (), seconds=4, key="not-the-key")
    check(rc == 2, f"said as the stream's error (exit {rc})")
    check("error: Api Key Is Not Valid" in out, "its words kept")
    check("then: closed 1008" in out, "the connection closed after it")
    check("end: token refused, again in 120 s" in out, "asked again after two minutes, longer in a row")
    check("not-the-key" not in out, "the token never printed")

    for flag, words, end in (("busy", "concurrent connections per user exceeded", "token in use, again in 120 s"),
                             ("held", "held: 4m59s", "held a while, again in 300 s"),
                             ("box", "Bounding Box Not Allowed For This Key", "refused, again in 600 s"),
                             ("malformed", "Subscription Object Is Malformed", "refused, again in 600 s")):
        rc, out, _ = case(f"refused: {flag}", ("--refuse", flag), seconds=4)
        check(rc == 2 and f"error: {words}" in out, f"said as the stream's error (exit {rc})")
        check(f"end: {end}" in out, f"then {end}")

    rc, out, log = case("HTTP 429 at the upgrade, Retry-After 7", ("--limit-after", "0", "--retry-after", "7"),
                        seconds=3)
    check(rc == 3 and "open: HTTP 429, Retry-After 7" in out, f"the refusal and its Retry-After read (exit {rc})")
    check("end: over the limit, again in 120 s" in out, "two minutes, more than Retry-After asks")
    rc, out, log = case("HTTP 429 at the upgrade, Retry-After 900", ("--limit-after", "0", "--retry-after", "900"),
                        seconds=3)
    check("end: over the limit, again in 901 s" in out, "never sooner than Retry-After asks")
    rc, out, log = case("HTTP 429 at the upgrade, Retry-After 1200 and blanks after it",
                        ("--limit-after", "0", "--retry-after", "1200", "--retry-after-pad"), seconds=3)
    check(rc == 3 and "open: HTTP 429, Retry-After 1200" in out, f"read past the blanks (exit {rc})")
    check("end: over the limit, again in 1201 s" in out, "and kept to")
    rc, out, log = case("HTTP 429 without Retry-After", ("--limit-after", "0"), seconds=3)
    check(rc == 3 and "open: HTTP 429, Retry-After 0" in out and "again in 120 s" in out,
          f"the streams all open: two minutes (exit {rc})")

    quick = {"AIS_PING_S": "1", "AIS_DEAD_S": "3"}
    rc, out, log = case("a quiet sea: no ships, pings answered", ("--quiet",), seconds=6, env=quick)
    check("confirmed" in out and "no data" not in out and "end: none" in out,
          "the connection kept: a pong is enough")
    rc, out, log = case("a silent stream: nothing, pings unanswered", ("--silent",), seconds=10, env=quick)
    check("no data for 3 s" in out, "given up once nothing came for the time")
    check("end: lost, again in 5 s" in out, "and opened again after a little")

    if FAILS:
        print(f"{len(FAILS)} failed")
        sys.exit(1)
    print("all passed")


if __name__ == "__main__":
    main()
