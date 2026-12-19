#!/usr/bin/env python3
"""A stand-in for Open Waters' stream, for the AIS Radar firmware's tests.

    python3 -I tools/mock_aisstream.py [--port 8765] [--key test-key]
        [--no-deflate] [--keep-context] [--fragment] [--text] [--ping S]
        [--ships N] [--sart] [--refuse busy|held|box|malformed]
        [--limit-after N] [--retry-after S] [--retry-after-pad] [--quiet]
        [--silent]

A WebSocket server in the clear (ws://127.0.0.1:PORT/v0/stream) that does
what wss://ais.openwaters.io/v0/stream does, as its documentation says it
(https://openwaters.io/api/ais/): aisstream.io's wire format, the
subscription expected within 3 s of the upgrade, its keys in any case,
APIKey and BoundingBoxes required, each box two [lat, lon] corners, the
message types aisstream.io's, the area at most 400 square degrees (a
personal token's); a token not the one given answered {"error": "Api Key
Is Not Valid"}, any error frame the stream's last, the connection then
closed 1008. Else a SubscriptionConfirmation -- for every subscription
sent, again ones too, which replace the box -- then the made-up ships round
the box's middle, their positions every second and their static data now
and then, each a binary frame of JSON (--text: text frames) -- compressed
(permessage-deflate) when the client offers it, each message alone unless
--keep-context.

--refuse answers the subscription with one of the other errors: the
token's streams all open (busy), a client held for asking past its limits
(held), a box the token may not have (box), a subscription not understood
(malformed). --limit-after N refuses every upgrade after the first N with
HTTP 429 and --retry-after's Retry-After (--retry-after-pad: blanks
after its number, as HTTP allows a field's value). --quiet: no ships, pings
answered, as a sea with none in it; --silent: nothing at all after the
confirmation, pings unanswered either, as a connection gone. --fragment
splits messages into frames; --ping sends a ping every S seconds. Each
connect, its User-Agent and each subscription said on stdout -- never the
token. Only the standard library.
"""
import argparse
import base64
import hashlib
import json
import math
import random
import socket
import struct
import sys
import threading
import time
import zlib

sys.dont_write_bytecode = True

GUID = b"258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
# aisstream.io's message type names, the ones FilterMessageTypes may name.
TYPE_NAMES = {
    "PositionReport", "UnknownMessage", "AddressedSafetyMessage", "AddressedBinaryMessage",
    "AidsToNavigationReport", "AssignedModeCommand", "BaseStationReport", "BinaryAcknowledge",
    "BinaryBroadcastMessage", "ChannelManagement", "CoordinatedUTCInquiry", "DataLinkManagementMessage",
    "DataLinkManagementMessageData", "ExtendedClassBPositionReport", "GroupAssignmentCommand",
    "GnssBroadcastBinaryMessage", "Interrogation", "LongRangeAisBroadcastMessage", "MultiSlotBinaryMessage",
    "SafetyBroadcastMessage", "ShipStaticData", "SingleSlotBinaryMessage", "StandardClassBPositionReport",
    "StandardSearchAndRescueAircraftReport", "StaticDataReport",
}
ERRORS = {
    "key": "Api Key Is Not Valid",
    "malformed": "Subscription Object Is Malformed",
    "box": "Bounding Box Not Allowed For This Key",
    "busy": "concurrent connections per user exceeded",
    "held": "held: 4m59s left, for asking past the connect limit; wait for Retry-After",
}
AREA_MAX = 400                          # square degrees, a personal token's
CONNECTS = [0]                          # upgrades asked, refused ones too
NAMES = ["NORDIC STAR", "SEA SPRITE", "NOORDZEE", "WESTERLING", "MORGENSTER", "CAPE ORANGE",
         "BALTIC WAVE", "PRINS FILIP", "ZEEAREND", "LADY GRACE", "OOSTERSCHELDE", "MARE NOSTRUM"]
TYPES = [70, 80, 60, 30, 52, 37, 36, 71, 81, 50, 31, 40]


def recv_exact(c, n):
    b = b""
    while len(b) < n:
        k = c.recv(n - len(b))
        if not k:
            raise ConnectionError("closed")
        b += k
    return b


def read_frame(c):
    h = recv_exact(c, 2)
    op, n = h[0] & 0x0F, h[1] & 0x7F
    if n == 126:
        n = struct.unpack(">H", recv_exact(c, 2))[0]
    elif n == 127:
        n = struct.unpack(">Q", recv_exact(c, 8))[0]
    if not h[1] & 0x80:
        raise ValueError("a client frame not masked")
    m = recv_exact(c, 4)
    p = bytes(b ^ m[i & 3] for i, b in enumerate(recv_exact(c, n)))
    return op, bool(h[0] & 0x80), bool(h[0] & 0x40), p


class Conn:
    def __init__(self, c, args):
        self.c, self.a = c, args
        self.lock = threading.Lock()
        self.box = None
        self.deflate = False
        self.z = None

    def send(self, op, payload, rsv1=False):
        frames = [payload]
        if self.a.fragment and op in (1, 2) and len(payload) > 20:
            cut = len(payload) // 3
            frames = [payload[:cut], payload[cut:2 * cut], payload[2 * cut:]]
        with self.lock:
            for i, p in enumerate(frames):
                b0 = (0x80 if i == len(frames) - 1 else 0) | (op if i == 0 else 0) | (0x40 if rsv1 and i == 0 else 0)
                n = len(p)
                h = bytes([b0, n]) if n < 126 else bytes([b0, 126]) + struct.pack(">H", n) if n < 65536 \
                    else bytes([b0, 127]) + struct.pack(">Q", n)
                self.c.sendall(h + p)

    def message(self, obj):
        data = json.dumps(obj, separators=(",", ":")).encode()
        op = 1 if self.a.text else 2
        if self.deflate:
            if not self.a.keep_context or self.z is None:
                self.z = zlib.compressobj(9, zlib.DEFLATED, -15)
            z = self.z.compress(data) + self.z.flush(zlib.Z_SYNC_FLUSH)
            assert z.endswith(b"\x00\x00\xff\xff")
            self.send(op, z[:-4], rsv1=True)
        else:
            self.send(op, data)

    def refuse(self, what):
        """An error frame, the stream's last, and the close Open Waters sends after it."""
        self.message({"error": ERRORS[what]})
        self.send(8, struct.pack(">H", 1008))
        print(f"mock: refused ({what}): {ERRORS[what]}", flush=True)


def handshake(c, args):
    req = b""
    while b"\r\n\r\n" not in req:
        k = c.recv(4096)
        if not k:
            raise ConnectionError("closed")
        req += k
    lines = req.decode("latin-1").split("\r\n")
    hdr = {l.split(":", 1)[0].strip().lower(): l.split(":", 1)[1].strip() for l in lines[1:] if ":" in l}
    CONNECTS[0] += 1
    print(f"mock: connect {CONNECTS[0]}, user-agent {hdr.get('user-agent', '')!r}", flush=True)
    if not lines[0].startswith("GET /v0/stream"):
        c.sendall(b"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n")
        raise ConnectionError("not the stream")
    if args.limit_after >= 0 and CONNECTS[0] > args.limit_after:
        pad = " \t" if args.retry_after_pad else ""
        ra = f"Retry-After: {args.retry_after}{pad}\r\n" if args.retry_after else ""
        body = b'{"error":"too many stream connects a minute from this address"}'
        c.sendall(f"HTTP/1.1 429 Too Many Requests\r\n{ra}Content-Type: application/json\r\n"
                  f"Content-Length: {len(body)}\r\n\r\n".encode() + body)
        print(f"mock: HTTP 429, Retry-After {args.retry_after}", flush=True)
        raise ConnectionError("over the limit")
    acc = base64.b64encode(hashlib.sha1(hdr["sec-websocket-key"].encode() + GUID).digest()).decode()
    ext = hdr.get("sec-websocket-extensions", "")
    deflate = "permessage-deflate" in ext and not args.no_deflate
    resp = ("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            f"Sec-WebSocket-Accept: {acc}\r\n")
    if deflate:
        resp += "Sec-WebSocket-Extensions: permessage-deflate" + \
                ("" if args.keep_context else "; server_no_context_takeover") + "; client_no_context_takeover\r\n"
    c.sendall((resp + "\r\n").encode())
    print(f"mock: upgraded, {'deflate' if deflate else 'uncompressed'}"
          f"{' (context kept)' if deflate and args.keep_context else ''}", flush=True)
    return deflate


def ship_msgs(i, lat, lon, t):
    mmsi = 205100000 + i * 1111 if i < 6 else 244600000 + i * 777
    name = NAMES[i % len(NAMES)]
    ang = (i * 47 + t * (1 + i % 3)) % 360
    dist = 0.04 + 0.02 * i
    la = lat + dist * math.cos(math.radians(ang))
    lo = lon + dist * math.sin(math.radians(ang)) / math.cos(math.radians(lat))
    meta = {"MMSI": mmsi, "MMSI_String": mmsi, "ShipName": name + " " * (20 - len(name)),
            "latitude": la, "longitude": lo, "time_utc": "2026-11-21 10:00:00.000000000 +0000 UTC"}
    moored = i % 4 == 3
    sog = 0.0 if moored else 4.0 + i
    if i < 6:
        pos = {"MessageType": "PositionReport", "MetaData": meta, "Message": {"PositionReport": {
            "Cog": (ang + 90) % 360, "Latitude": la, "Longitude": lo, "MessageID": 1,
            "NavigationalStatus": 5 if moored else 0, "Sog": sog, "TrueHeading": int((ang + 92) % 360),
            "UserID": mmsi, "Valid": True}}}
    else:
        pos = {"MessageType": "StandardClassBPositionReport", "MetaData": meta, "Message": {
            "StandardClassBPositionReport": {"Cog": (ang + 90) % 360, "Latitude": la, "Longitude": lo,
                                             "Sog": sog, "TrueHeading": 511, "UserID": mmsi, "Valid": True}}}
    static = {"MessageType": "ShipStaticData", "MetaData": meta, "Message": {"ShipStaticData": {
        "CallSign": f"ON{i:03d}", "Destination": "OOSTENDE", "Dimension": {"A": 60 + i * 5, "B": 20, "C": 6, "D": 6},
        "Eta": {"Month": 11, "Day": 22, "Hour": 6, "Minute": 30}, "ImoNumber": 9100000 + i,
        "MaximumStaticDraught": 4.5, "MessageID": 5, "Name": name + "@" * (20 - len(name)),
        "Type": TYPES[i % len(TYPES)], "UserID": mmsi, "Valid": True}}}
    return pos, static


def check_sub(p, args):
    """What is wrong with a subscription, as Open Waters' /v0 says it, or None; and its box."""
    try:
        sub = {k.lower(): v for k, v in json.loads(p).items()}
    except (ValueError, AttributeError):
        return "malformed", None
    boxes, types = sub.get("boundingboxes"), sub.get("filtermessagetypes", [])
    if not isinstance(sub.get("apikey"), str) or not isinstance(boxes, list) or not boxes:
        return "malformed", None
    try:
        area = 0.0
        for (a1, o1), (a2, o2) in boxes:
            if not (-90 <= a1 <= 90 and -90 <= a2 <= 90 and -180 <= o1 <= 180 and -180 <= o2 <= 180):
                return "malformed", None
            area += abs(a2 - a1) * abs(o2 - o1)
    except (TypeError, ValueError):
        return "malformed", None
    if not isinstance(types, list) or any(t not in TYPE_NAMES for t in types):
        return "malformed", None
    if sub["apikey"] != args.key:
        return "key", None
    if area > AREA_MAX:
        return "box", None
    return None, (boxes[0], area, len(types))


def serve(c, addr, args):
    c.settimeout(None)
    try:
        conn = Conn(c, args)
        conn.deflate = handshake(c, args)
        c.settimeout(3)
        op, fin, rsv1, p = read_frame(c)
        bad, got = check_sub(p, args)
        if bad or args.refuse:
            conn.refuse(bad or args.refuse)
            return
        conn.box = got[0]
        print(f"mock: subscribed, box {conn.box}, {got[1]:.2f} square degrees, types {got[2]}", flush=True)
        conn.message({"MessageType": "SubscriptionConfirmation", "Message": {"CompressionEnabled": conn.deflate}})
        if args.silent:
            while True:                     # a connection gone: nothing heard, nothing answered
                try:
                    if read_frame(c)[0] == 8:
                        return
                except socket.timeout:
                    pass
        c.settimeout(0.2)
        t, last_ping, sent = 0, time.time(), 0
        while True:
            (a1, o1), (a2, o2) = conn.box
            lat, lon = (a1 + a2) / 2, (o1 + o2) / 2
            for i in range(0 if args.quiet else args.ships):
                pos, static = ship_msgs(i, lat, lon, t)
                conn.message(pos)
                sent += 1
                if t % 5 == i % 5:
                    conn.message(static)
                    sent += 1
            if args.sart and t == 2 and not args.quiet:
                conn.message({"MessageType": "PositionReport", "MetaData": {"MMSI": 970123456, "ShipName": "SART"},
                              "Message": {"PositionReport": {"Latitude": lat + 0.01, "Longitude": lon - 0.02,
                                                             "NavigationalStatus": 14, "Sog": 0, "Cog": 360,
                                                             "TrueHeading": 511, "UserID": 970123456}}})
            if args.ping and time.time() - last_ping > args.ping:
                conn.send(9, b"mock")
                last_ping = time.time()
            end = time.time() + 1
            while time.time() < end:
                try:
                    op, fin, rsv1, p = read_frame(c)
                except socket.timeout:
                    continue
                if op == 8:
                    print(f"mock: the client closed, {sent} messages sent", flush=True)
                    return
                if op == 9:
                    conn.send(10, p)
                elif op == 1:
                    bad, got = check_sub(p, args)
                    if bad:
                        conn.refuse(bad)
                        return
                    conn.box = got[0]
                    print(f"mock: subscribed again, box {conn.box}", flush=True)
                    conn.message({"MessageType": "SubscriptionConfirmation",
                                  "Message": {"CompressionEnabled": conn.deflate}})
            t += 1
    except (ConnectionError, OSError, ValueError) as e:
        print(f"mock: {addr[0]}: {e}", flush=True)
    finally:
        c.close()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--key", default="test-key")
    ap.add_argument("--no-deflate", action="store_true")
    ap.add_argument("--keep-context", action="store_true")
    ap.add_argument("--fragment", action="store_true")
    ap.add_argument("--ping", type=float, default=0)
    ap.add_argument("--ships", type=int, default=8)
    ap.add_argument("--sart", action="store_true")
    ap.add_argument("--text", action="store_true")
    ap.add_argument("--refuse", choices=["busy", "held", "box", "malformed"])
    ap.add_argument("--limit-after", type=int, default=-1)
    ap.add_argument("--retry-after", type=int, default=0)
    ap.add_argument("--retry-after-pad", action="store_true")
    ap.add_argument("--quiet", action="store_true")
    ap.add_argument("--silent", action="store_true")
    args = ap.parse_args()
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("127.0.0.1", args.port))
    s.listen(4)
    print(f"mock: ws://127.0.0.1:{s.getsockname()[1]}/v0/stream", flush=True)
    while True:
        c, addr = s.accept()
        threading.Thread(target=serve, args=(c, addr, args), daemon=True).start()


if __name__ == "__main__":
    main()
