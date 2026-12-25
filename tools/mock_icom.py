#!/usr/bin/env python3
"""A stand-in Icom radio on the LAN, for the icom firmware's client
(components/icom_client) without a radio: the control, CI-V and audio streams
RS-BA1 and wfview speak, over a radio that is only state. It never transmits:
a key moves this mock's own flag, and is logged.

    python3 -I tools/mock_icom.py                    an IC-7300MK2 on 127.0.0.1:50001-3
    python3 -I tools/mock_icom.py --model IC-705 --bind 0.0.0.0

It takes any network user. What it grants, and in which packets it sends 20 ms
of audio, is the model's: an IC-7300MK2 refuses 24 kHz with FFFFFFFF and sends
48 kHz as 682 and 278 samples (measured on one, GitHub #59); the others are
given 24 kHz.

Faults, for what a good network and a quick radio never show:
    --latency MS      every CI-V answer this much later, still in order
    --late-tx MS      a key moves the transmitter at once, but 1C 00 says RX
                      for this long after it
    --refuse-tx       a key is answered FB and the radio stays on receive
    --lose-key N      the first N keys (1C 00 01) are lost on the way. As the
                      protocol has it, the radio asks for a packet it misses
                      again -- every 100 ms, four times (wfview's server does)
                      -- and does what comes when it comes, late or not
    --ask-after MS    ...the first time this long after it was missed
    --keep-tx         still on the air after the client that keyed it has gone:
                      wfview's server does not unkey the radio behind it. Without
                      it the transmitter stops with the session, as an IC-705's

What this is NOT: a radio. Whether a real one asks for lost packets, how soon
its 1C 00 follows a key, and what it does with a key whose client is gone are
this mock's options, not measurements.

The tests import it (Radio) and steer it themselves.
"""
import argparse
import heapq
import math
import select
import socket
import struct
import sys
import threading
import time

# By model: its CI-V address, the stream rate it grants, its 20 ms of audio in
# samples a packet, the 1A 05 numbers of its modulation inputs (DATA OFF MOD,
# DATA MOD) as the client knows them; a receiver has nothing to key.
MODELS = {
    "IC-7300MK2": dict(civ=0xB6, rate=48000, split=(682, 278), modin=(0x0084, 0x0085)),
    "IC-7300":    dict(civ=0x94, rate=24000, split=(480,), modin=()),
    "IC-705":     dict(civ=0xA4, rate=24000, split=(480,), modin=(0x0118, 0x0119)),
    "IC-7610":    dict(civ=0x98, rate=24000, split=(480,), modin=(0x0091, 0x0092)),
    "IC-R8600":   dict(civ=0x96, rate=24000, split=(480,), modin=(), rx_only=True),
}
KEY, UNKEY, ASK_TX = b"\x1c\x00\x01", b"\x1c\x00\x00", b"\x1c\x00"
ASK_EVERY, ASK_TIMES = 0.1, 4


def bcd(v):
    return (v // 10 % 10) << 4 | v % 10


def unbcd(b):
    return (b >> 4) * 10 + (b & 15)


def level(v):
    return bytes([bcd(v // 100), bcd(v % 100)])


class Stream:
    """The radio's end of one UDP stream: its client, its own packet numbers,
    and the client's it has not had."""

    def __init__(self, bind, port, my_id):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind((bind, port))
        self.sock.setblocking(False)
        self.port = self.sock.getsockname()[1]
        self.my_id = my_id
        self.reset()

    def reset(self):
        self.peer, self.client_id = None, 0
        self.ready = False
        self.seq, self.ping_seq, self.t_ping = 1, 0, 0.0
        self.last = 0               # the client's last tracked number: it counts from 1
        self.missing = {}           # number -> [when to ask, times asked]


class Radio:
    """One radio. Steer it with its fields and lose(), ask(), hand(), disconnect();
    .log is what happened, as (seconds, what, detail):

        session n          a client's are-you-there
        ask rx, tx, ok     its stream request, Hz
        civ body           a CI-V command, as it was done
        lost body          one that never came
        again n            packet n asked for once more
        filled n           ...and an empty packet came in its place
        tx on|off why      its transmitter: "key", "unkey", "hand", "the session"
        gone why           the session's end
    """

    def __init__(self, model="IC-7300MK2", port=0, bind="127.0.0.1", latency=0.0, late_tx=0.0,
                 refuse_tx=False, keep_tx=False, ask_after=ASK_EVERY, stale_s=15.0):
        self.be(model)
        self.bind = bind
        self.latency, self.late_tx, self.refuse_tx = latency, late_tx, refuse_tx
        self.keep_tx, self.ask_after, self.stale_s = keep_tx, ask_after, stale_s
        self.deaf = self.mute = False       # the network gone, both ways; only the way back
        self.civ_lag = 0.0          # CI-V read this much later than the other streams
        self.audio = True           # its receive audio
        self.freq, self.mode, self.data, self.filt, self.width = 14074000, 1, 0, 1, 31
        self.funcs = {0x12: 2, 0x02: 0}                     # 16: AGC, preamp
        self.levels = {0x02: 255, 0x03: 0, 0x0A: 128}       # 14: RF gain, squelch, RF power
        self.sub = 0                                        # 07 D2: MAIN
        self.keyed = None           # who has it on the air: "key", "hand", None
        self.t_keyed = 0.0
        self.log, self.uplink = [], []      # uplink: (session, seconds, the datagram)
        self.sessions = 0
        self.changed = threading.Condition()
        self._lose, self._due, self._n = [], [], 0
        self._civ_n = self._aud_n = 0
        self._heard, self._t_rx = 0.0, 0.0
        self.t0 = time.monotonic()
        self.ctl = Stream(bind, port, 0x52430001)
        self.civ = Stream(bind, port + 1 if port else 0, 0x52430002)
        self.aud = Stream(bind, port + 2 if port else 0, 0x52430003)
        self.port = self.ctl.port
        self._stop = False
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()

    # ------------------------------------------------------------- steering

    def be(self, model):
        """This radio -- and later another at the same address and port, as a
        server may have: from the next session on."""
        m = MODELS[model]
        self.model, self.civ_addr, self.rate, self.split = model, m["civ"], m["rate"], m["split"]
        self.rx_only = m.get("rx_only", False)
        self.modin = {n: 0 for n in m["modin"]}             # 1A 05: MIC
        # A 1 kHz tone at -12 dBFS: 20 ms is twenty of its periods at either
        # rate, so every 20 ms is the same block.
        tone = [int(8192 * math.sin(2 * math.pi * 1000 * i / self.rate)) for i in range(sum(self.split))]
        self._block, at = [], 0
        for n in self.split:
            self._block.append(struct.pack("<%dh" % n, *tone[at:at + n]))
            at += n

    def now(self):
        return time.monotonic() - self.t0

    def note(self, what, *detail):
        with self.changed:
            self.log.append((self.now(), what, *detail))
            self.changed.notify_all()

    def lose(self, body, times=1):
        """The next `times` CI-V commands that are `body` never arrive."""
        self._lose += [bytes(body)] * times

    def ask(self):
        """Asks now for every packet it misses, whatever ask_after says."""
        for s in (self.ctl, self.civ, self.aud):
            for m in list(s.missing.values()):
                m[0] = 0

    def hand(self, on):
        """The radio's own microphone keyed, or let go."""
        self._transmit("hand" if on else None, "hand")

    def disconnect(self):
        """The radio ends the session itself."""
        self._later(0, lambda: (self._status(0, gone=True), self._leave("the radio's own doing")))

    def on_air(self):
        return self.keyed is not None

    def wait(self, pred, timeout):
        """Until pred(self), `timeout` seconds at most: whether it came."""
        end = time.monotonic() + timeout
        with self.changed:
            while not pred(self):
                left = end - time.monotonic()
                if left <= 0:
                    return False
                self.changed.wait(min(left, 0.05))
        return True

    def done(self, body, since=0.0):
        """When each CI-V command that is `body` was done, from `since`."""
        return [e[0] for e in list(self.log) if e[1] == "civ" and e[2] == bytes(body) and e[0] >= since]

    def stop(self):
        self._stop = True
        self._thread.join(2)
        for s in (self.ctl, self.civ, self.aud):
            s.sock.close()

    # -------------------------------------------------------------- packets

    def _send(self, s, kind, seq, body=b"", length=None):
        if s.peer and not self.deaf and not self.mute:
            d = struct.pack("<IHHII", length or 16 + len(body), kind, seq & 0xFFFF, s.my_id, s.client_id) + body
            try:
                s.sock.sendto(d, s.peer)
            except OSError:
                pass                # the client's socket closed: nobody there

    def _tracked(self, s, body):
        self._send(s, 0, s.seq, body)
        s.seq = s.seq + 1 & 0xFFFF

    def _later(self, wait, fn):
        with self.changed:
            self._n += 1
            heapq.heappush(self._due, (time.monotonic() + wait, self._n, fn))

    # ------------------------------------------------------------ the radio

    def _transmit(self, who, why):
        was, self.keyed = self.keyed, who
        if who and not was:
            self.t_keyed = time.monotonic()
            self.note("tx", "on", why)
        elif was and not who:
            self.note("tx", "off", why)

    def _says_tx(self):
        return self.on_air() and time.monotonic() - self.t_keyed >= (self.late_tx if self.keyed == "key" else 0)

    def _command(self, b):
        """One CI-V command done: its answer."""
        ok, ng = b"\xfb", b"\xfa"
        c, r = b[0], b[1:]
        if c == 0x1C and r[:1] == b"\x00" and not self.rx_only:
            if len(r) == 1:
                return b + bytes([self._says_tx()])
            if r[1] == 1 and not self.refuse_tx:
                if not self.keyed:
                    self._transmit("key", "key")
            elif r[1] == 0 and self.keyed == "key":     # a hand on the microphone's PTT keeps it
                self._transmit(None, "unkey")
            return ok
        if c == 0x03 and not r:
            f = self.freq
            return b + bytes(bcd(f // 100 ** i % 100) for i in range(5))
        if c == 0x05 and len(r) == 5:
            self.freq = sum(unbcd(x) * 100 ** i for i, x in enumerate(r))
            return ok
        if c == 0x26 and r[:1] == b"\x00":
            if len(r) == 1:
                return b + bytes([self.mode, self.data, self.filt])
            self.mode, self.data, self.filt = r[1:4]
            return ok
        if c == 0x1A and r[:1] == b"\x03":
            if len(r) == 1:
                return b + bytes([bcd(self.width)])
            self.width = unbcd(r[1])
            return ok
        if c == 0x1A and r[:1] == b"\x05" and len(r) >= 3 and (r[1] << 8 | r[2]) in self.modin:
            n = r[1] << 8 | r[2]
            if len(r) == 3:
                return b + bytes([self.modin[n]])
            self.modin[n] = r[3]
            return ok
        if c == 0x16 and r and r[0] in self.funcs:
            if len(r) == 1:
                return b + bytes([self.funcs[r[0]]])
            self.funcs[r[0]] = r[1]
            return ok
        if c == 0x14 and r and r[0] in self.levels:
            if len(r) == 1:
                return b + level(self.levels[r[0]])
            self.levels[r[0]] = unbcd(r[1]) * 100 + unbcd(r[2])
            return ok
        if c == 0x15 and len(r) == 1:
            return b + level(60 if r[0] == 0x02 else 50)
        if c == 0x21 and len(r) == 1 and r[0] == 0:
            return b + b"\x00\x00\x00"
        if c == 0x07 and r == b"\xd2" and self.model == "IC-7610":
            return b + bytes([self.sub])
        return ng

    def _frame(self, f):
        if len(f) < 6 or f[:2] != b"\xfe\xfe" or f[2] != self.civ_addr:
            return
        body = f[4:-1]
        self.note("civ", body)
        a = b"\xfe\xfe" + bytes([f[3], self.civ_addr]) + self._command(body) + b"\xfd"

        def answer(session=self.sessions):
            if session == self.sessions:
                self._tracked(self.civ, b"\xc1" + struct.pack("<H", len(a)) + struct.pack(">H", self._civ_n) + a)
                self._civ_n = self._civ_n + 1 & 0xFFFF
        if self.latency:
            self._later(self.latency, answer)
        else:
            answer()

    # ---------------------------------------------------------- the session

    def _session(self, addr, client_id):
        if self.sessions and self.ctl.peer:
            self._leave("another took its place")
        self.sessions += 1
        for s in (self.ctl, self.civ, self.aud):
            s.reset()
        self.ctl.peer, self.ctl.client_id = addr, client_id
        self._civ_n = self._aud_n = 0
        self.note("session", self.sessions)

    def _leave(self, why):
        if not self.ctl.peer:
            return
        self.note("gone", why)
        for s in (self.ctl, self.civ, self.aud):
            s.reset()
        if self.keyed == "key" and not self.keep_tx:
            self._transmit(None, "the session")

    def _status(self, err, gone=False):
        b = bytearray(0x40)
        struct.pack_into("<I", b, 0x20, err)
        b[0x30] = gone
        if not err and not gone:
            struct.pack_into(">H", b, 0x32, self.civ.port)
            struct.pack_into(">H", b, 0x36, self.aud.port)
        self._tracked(self.ctl, bytes(b))

    def _on_ctl(self, d):
        s = self.ctl
        if len(d) == 0x80:                                  # the login: any user
            b = bytearray(0x50)
            b[0x0A:0x0C] = d[0x1A:0x1C]
            struct.pack_into("<I", b, 0x0C, 0x5EC0FFEE)
            self._tracked(s, bytes(b))
        elif len(d) == 0x40:                                # a token taken, renewed or dropped
            b = bytearray(0x30)
            b[4], b[5] = 2, d[0x15]
            self._tracked(s, bytes(b))
            if d[0x15] == 0x02:
                caps = bytearray(0x98)
                caps[0x32:0x42] = struct.pack("<7xH1x6s", 0x8010, b"\x02\x00\x5e\x00\x00\x01")
                caps[0x42:0x42 + len(self.model)] = self.model.encode()
                caps[0x84] = self.civ_addr
                self._tracked(s, bytes(caps))
                self._tracked(s, bytes(0x80))               # whose it is: nobody's
        elif len(d) == 0x90 and d[0x15] == 0x03:            # the streams, please
            rx, tx = struct.unpack_from(">II", d, 0x74)
            ok = rx == tx == self.rate and d[0x70:0x74] == b"\x01\x01\x04\x04"
            self.note("ask", rx, tx, ok)
            self._status(0 if ok else 0xFFFFFFFF)

    def _on_civ(self, d):
        if len(d) > 0x15 and d[0x10] == 0xC1 and struct.unpack_from("<H", d, 0x11)[0] + 0x15 == len(d):
            for f in d[0x15:].split(b"\xfd")[:-1]:
                self._frame(f + b"\xfd")

    def _on_audio(self, d):
        self.uplink.append((self.sessions, self.now(), d))

    def _arrived(self, s, seq, idle):
        """A tracked packet's number. What it steps over is missing."""
        if seq in s.missing:
            del s.missing[seq]
            if idle:
                self.note("filled", seq)
            return
        step = seq - s.last & 0xFFFF
        if 0 < step < 0x8000:
            for i in range(1, step):
                s.missing[s.last + i & 0xFFFF] = [time.monotonic() + self.ask_after, 0]
            s.last = seq

    def _packet(self, s, d, addr):
        if self.deaf or len(d) < 16:
            return
        length, kind, seq, sent, _ = struct.unpack_from("<IHHII", d)
        if length != len(d) or (addr != s.peer and kind != 0x03):
            return
        self._heard = time.monotonic()
        if kind == 0x03 and len(d) == 16:                   # are you there
            if s is self.ctl:
                if s.peer != addr or s.client_id != sent:
                    self._session(addr, sent)
            else:
                s.peer, s.client_id = addr, sent
            self._send(s, 0x04, 0)
        elif kind == 0x06 and len(d) == 16:                 # are you ready
            s.ready = True
            self._send(s, 0x06, 1)
            if s is self.aud:
                self._t_rx = time.monotonic()
        elif kind == 0x05 and len(d) == 16:                 # goodbye
            if s is self.ctl:
                self._leave("goodbye")
        elif kind == 0x07 and len(d) == 0x15:
            if d[0x10] == 0:
                self._send(s, 0x07, seq, b"\x01" + d[0x11:0x15])
            elif seq == s.ping_seq:
                s.ping_seq = s.ping_seq + 1 & 0xFFFF
        elif kind == 0x00 and seq:
            if s is self.civ and d[0x19:-1] in self._lose:
                self._lose.remove(d[0x19:-1])
                self.note("lost", d[0x19:-1])
                return
            self._arrived(s, seq, len(d) == 16)
            if len(d) > 16:
                (self._on_ctl if s is self.ctl else self._on_civ if s is self.civ else self._on_audio)(d)

    # ------------------------------------------------------------- the loop

    def _tick(self):
        t = time.monotonic()
        while self._due and self._due[0][0] <= t:
            with self.changed:
                fn = heapq.heappop(self._due)[2]
            fn()
        if self.ctl.peer and t - self._heard > self.stale_s:
            self._leave("silent for %g s" % self.stale_s)
        for s in (self.ctl, self.civ, self.aud):
            if not s.peer:
                continue
            if t - s.t_ping >= 0.5:
                s.t_ping = t
                self._send(s, 0x07, s.ping_seq, b"\x00" + struct.pack("<I", int(self.now() * 1000)))
            for seq, m in list(s.missing.items()):
                if t >= m[0]:
                    if m[1] == ASK_TIMES:
                        del s.missing[seq]
                        continue
                    m[0], m[1] = t + ASK_EVERY, m[1] + 1
                    self.note("again", seq)
                    self._send(s, 0x01, seq)
        while self.aud.ready and self._t_rx <= t:
            self._t_rx += 0.02
            for pcm in self._block if self.audio else ():
                self._tracked(self.aud, struct.pack("<H", 0x0080) + struct.pack(">HHH", self._aud_n, 0, len(pcm)) + pcm)
                self._aud_n = self._aud_n + 1 & 0xFFFF

    def _run(self):
        streams = {s.sock: s for s in (self.ctl, self.civ, self.aud)}
        while not self._stop:
            for sock in select.select(list(streams), [], [], 0.002)[0]:
                while True:
                    try:
                        d, addr = sock.recvfrom(4096)
                    except BlockingIOError:
                        break
                    except OSError:
                        continue
                    s = streams[sock]
                    if s is self.civ and self.civ_lag:
                        self._later(self.civ_lag, lambda s=s, d=d, addr=addr: self._packet(s, d, addr))
                    else:
                        self._packet(s, d, addr)
            self._tick()


def main():
    ap = argparse.ArgumentParser(description="A stand-in Icom radio on the LAN. Nothing is transmitted.")
    ap.add_argument("--model", default="IC-7300MK2", choices=sorted(MODELS))
    ap.add_argument("--bind", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=50001, help="control; CI-V and audio on the next two")
    ap.add_argument("--latency", type=float, default=0, metavar="MS")
    ap.add_argument("--late-tx", type=float, default=0, metavar="MS")
    ap.add_argument("--refuse-tx", action="store_true")
    ap.add_argument("--keep-tx", action="store_true")
    ap.add_argument("--lose-key", type=int, default=0, metavar="N")
    ap.add_argument("--ask-after", type=float, default=ASK_EVERY * 1000, metavar="MS")
    a = ap.parse_args()
    r = Radio(a.model, a.port, a.bind, a.latency / 1000, a.late_tx / 1000, a.refuse_tx, a.keep_tx, a.ask_after / 1000)
    r.lose(KEY, a.lose_key)
    print("mock %s, CI-V %02X, on %s:%d-%d" % (r.model, r.civ_addr, a.bind, r.port, r.port + 2), flush=True)
    at = heard = 0
    try:
        while True:
            r.wait(lambda r: len(r.log) > at, 1)
            for e in r.log[at:]:
                if e[1] == "civ" and len(e[2]) <= 2 and e[2][0] not in (0x05, 0x07):
                    continue                                # a question: twenty a second
                print("%8.3f  %s" % (e[0], " ".join(x.hex(" ") if isinstance(x, bytes) else str(x) for x in e[1:])),
                      flush=True)
            at = len(r.log)
            if not r.on_air() and len(r.uplink) > heard:
                print("%8.3f  %d audio packets from the client" % (r.now(), len(r.uplink) - heard), flush=True)
                heard = len(r.uplink)
    except KeyboardInterrupt:
        r.stop()


if __name__ == "__main__":
    sys.exit(main())
