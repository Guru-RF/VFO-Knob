#!/usr/bin/env python3
"""Mock FlexRadio: its API on TCP 4992, and its discovery broadcast.

For the multiflex firmware's memories, antennas and discovery, without a
radio: what a FLEX-6600 on SmartSDR 4.2.20 says, as the knob's own probes
recorded it (a slice's ant_list and tx_ant_list) and as FlexLib and
AetherSDR read it (the memories, the discovery packet). It never transmits:
`xmit 1`, `transmit tune 1` and `atu start` are refused, loudly.

    python3 tools/mock_flex.py                     the API on 127.0.0.1:4992
    python3 tools/mock_flex.py --announce          ...and its broadcast, to
                                                   127.0.0.1:4992 once a second
    python3 tools/mock_flex.py --host 0.0.0.0 --announce --to 255.255.255.255
                                                   a mock radio on the LAN, for
                                                   a knob to find and join

Faults, for the paths the real radio does not take every day:
    --refuse-apply      `memory apply` answered with an error: the knob tunes
                        the slice by hand instead
    --air-on-apply      the first `memory apply` finds another station on the
                        air, for a second: the knob tunes nothing meanwhile
    --quiet-apply       `memory apply` brings no slice status: the knob shows
                        the memory from its own list
    --change-after S    S seconds in, a memory renamed, one added, one removed

The station's MIC profile (GitHub #31): the knob keeps the name its page
sets, and says nothing to the radio about it. Whatever would change what the
radio transmits with, or ask after it -- `profile ...` of any kind, `info`
(the radio's particulars, its SmartSDR among them), `transmit set ...` (VOX,
DAX, transmit inhibit and the rest), `mic ...` -- is refused, loudly ("!!!").
    --profile-status    the radio says its MIC profiles unasked, as after
                        another station's load: `profile mic list=` and
                        `profile mic current=`, and current= again 2 s on
    --air-on-connect S  another station on the air S seconds from `sub tx all`
    --drop-after S      S seconds in, the knob's connection dropped, once
    --station           a SmartSDR station on the radio, owning the slice:
                        for a knob that dials for it
    --fw-version V      the software_ver its answer to `info` would carry
                        (4.2.20.41343); none: no software_ver; silent: no
                        answer at all -- an old radio, or one that does not
                        say, for a knob that must not ask

The radio's own bands beyond HF and 6 m (GitHub #52): a FLEX-6700's 2 m, and
the transverters SmartSDR's Xvtr tab has -- `sub xvtr all` brings them, in
the form FlexLib reads ("xvtr 0 name=1296 rf_freq=1296.000000 if_freq=...
is_valid=1"). `slice tune` takes a frequency the radio has a band for and
refuses the rest (5000000C, out of range); on a band change the panadapter
says which (band=, xvtr=), as SmartSDR's direct entry picks one (its guide,
31.2): the band it is on if that one covers it, else the latest used. The
transverters' edges are this mock's own, given with each: the real radio's
status carries none. Synthetic, every one of them.
    --model M           the model it announces (FLEX-6600); FLEX-6700: its
                        receiver to 72 MHz, and its own 2 m, 135 to 165 MHz
    --xvtr SPEC         a transverter, idx:name:rf:if:lo-hi[:flags] in MHz --
                        flags i (not valid), r (receive only); again for more
    --xvtr-later S      S seconds in: one added, the first removed, another
                        made not valid
    --xvtr-junk         statuses no transverter has: malformed, partial, too
                        many, too long, two on one frequency
    --forget-xvtr N     transverter N deleted while the knob is away
                        (with --drop-after): the next session has none of it
    --model-after-drop M  another model at the address after the drop
Whatever would set a transverter up, or move a band by its button -- `xvtr
create|remove|set`, `display pan set ... band=` -- is refused, loudly.

As a FLEX-6600 does (AetherSDR #1871), `memory apply` sets the slice's
repeater direction, offset and tone but leaves tx_offset_freq -- what moves
the transmitter -- as it was: a client sets that itself. Every change to it
is logged as "transmits on <MHz>", where the slice's next over would go.

The protocol, as flex_client.c speaks it: C<seq>|<command> in, R<seq>|<hex
code>|<text> back, S<handle>|<object> key=value ... for what changed; V and
H to greet. A space in a value travels as 0x7F.
"""
import argparse
import socket
import struct
import sys
import threading
import time

ARGS = None
LOCK = threading.Lock()
CLIENTS = []                       # (sock, handle)
HANDLE0 = 0x2C470BCA

SLICE = {
    "in_use": "1", "sample_rate": "24000", "RF_frequency": "14.200000",
    "index_letter": "A", "rit_on": "0", "rit_freq": "0", "xit_on": "0", "xit_freq": "0",
    "rxant": "ANT1", "mode": "USB", "wide": "0", "filter_lo": "100", "filter_hi": "2800",
    "step": "100", "agc_mode": "med", "pan": "0x40000000", "txant": "ANT1", "lock": "0",
    "tx": "1", "active": "1", "audio_level": "50", "audio_mute": "0",
    "ant_list": "ANT1,ANT2,RX_A,RX_B,XVTA,XVTB",
    "mode_list": "LSB,USB,AM,CW,DIGL,DIGU,SAM,FM,NFM,DFM,RTTY",
    "repeater_offset_dir": "SIMPLEX", "fm_repeater_offset_freq": "0.000000",
    "tx_offset_freq": "0.000000", "fm_tone_mode": "OFF", "fm_tone_value": "67.0",
    "rfgain": "8", "tx_ant_list": "ANT1,ANT2,XVTA,XVTB", "max_internal_pa_power": "100",
}

DEL = "\x7f"                       # the API's space

# The radio's MIC profiles, for --profile-status: what it says, unasked.
MIC_PROFILES = ["Default", "Default FHM-1", "VFO-Knob"]
STATION = 0x31CE0037               # --station's, and its id
STATION_ID = "11111111-2222-4333-8444-555555555555"


def mem(idx, freq, name, mode, lo, hi, group="", repeater="SIMPLEX", offset="0.000000",
        tone_mode="OFF", tone="67.0"):
    return {"idx": idx, "owner": "ON6URE", "group": group.replace(" ", DEL), "freq": freq,
            "name": name.replace(" ", DEL), "mode": mode, "step": "100", "repeater": repeater,
            "repeater_offset": offset, "tone_mode": tone_mode, "tone_value": tone, "power": "100",
            "rx_filter_low": str(lo), "rx_filter_high": str(hi), "highlight": "0",
            "highlight_color": "0x00000000", "squelch": "1", "squelch_level": "20",
            "rtty_mark": "2125", "rtty_shift": "170", "digl_offset": "2210", "digu_offset": "1500"}


# Out of frequency order, as a radio numbers them as they were made.
MEMORIES = [
    mem(0, "14.074000", "FT8", "DIGU", 0, 3000, "Digital"),
    mem(1, "7.090000", "Belgian net", "LSB", -2800, -100, "Nets"),
    mem(2, "29.620000", "ON0TEN", "FM", -8000, 8000, "Repeaters", "DOWN", "0.100000",
        "CTCSS_TX", "79.7"),
    mem(4, "3.700000", "", "LSB", -2800, -100),
    mem(7, "50.150000", "6m beacons", "USB", 100, 2800, "Beacons"),
    # 70 cm, 7.6 MHz down, and one shifted up: the offset's sign and its MHz.
    mem(11, "439.150000", "ON0LG", "FM", -8000, 8000, "Repeaters", "DOWN", "7.600000",
        "CTCSS_TX", "74.4"),
    mem(12, "145.000000", "Up test", "FM", -8000, 8000, "Repeaters", "UP", "0.600000"),
]


def log(*a):
    print(f"[{time.strftime('%H:%M:%S')}]", *a, flush=True)


# --- the radio's bands: its own, and its transverters (GitHub #52) ----------

XVTRS = {}                         # idx -> dict, as --xvtr gives them
PAN = {"band": "20", "xvtr": ""}   # the band the panadapter is on
RECENT = []                        # bands by their latest use, the latest last


def xvtr_spec(spec):
    """idx:name:rf:if:lo-hi[:flags] -> its record."""
    p = spec.split(":")
    lo, hi = (float(v) for v in p[4].split("-"))
    flags = p[5] if len(p) > 5 else ""
    return int(p[0]), {"name": p[1], "rf": p[2], "if": p[3], "lo": lo, "hi": hi,
                       "valid": "i" not in flags, "rx_only": "r" in flags, "order": int(p[0])}


def xvtr_status(idx, x):
    return (f"xvtr {idx} name={x['name'].replace(' ', DEL)} rf_freq={float(x['rf']):.6f} "
            f"if_freq={float(x['if']):.6f} lo_error=0.000000 max_power=0.0 rx_gain=0.0 "
            f"order={x['order']} rx_only={int(x['rx_only'])} is_valid={int(x['valid'])} "
            f"preferred=0 two_meter_int=0")


def native_top():
    return 72.0 if ARGS.model == "FLEX-6700" else 54.0


def bands_for(mhz):
    """Every band that covers a frequency, as (band, xvtr name)."""
    out = []
    if 0.03 <= mhz <= native_top():
        out.append(("20" if mhz < 54.0 else "4", ""))
    if ARGS.model == "FLEX-6700" and 135.0 <= mhz <= 165.0:
        out.append(("2", ""))
    for idx, x in sorted(XVTRS.items()):
        if x["valid"] and x["lo"] <= mhz <= x["hi"]:
            out.append((f"x{idx}", x["name"]))
    return out


def on_band(band):
    """The panadapter on a band: said to everyone, as the radio says it."""
    if band in RECENT:
        RECENT.remove(band)
    RECENT.append(band)
    if (PAN["band"], PAN["xvtr"]) == band:
        return
    PAN["band"], PAN["xvtr"] = band
    owner = STATION if ARGS.station else HANDLE0
    to_all(f"display pan 0x40000000 client_handle=0x{owner:08X} center={SLICE['RF_frequency']} "
           f"band={band[0]} xvtr={band[1].replace(' ', DEL)}")
    log(f"band: {band[0]}" + (f", transverter {band[1]}" if band[1] else ""))


def xvtr_junk(c, h):
    """--xvtr-junk: what no transverter's status should be, and what one
    may yet be -- in parts, too many, too long, two on one frequency."""
    lines = [
        "xvtr", "xvtr abc name=x is_valid=1", "xvtr -1 name=x rf_freq=500 is_valid=1",
        "xvtr 300 name=y rf_freq=500 is_valid=1", "xvtr 5 rf_freq=nan is_valid=1",
        "xvtr 6 name=VERYLONGNAME rf_freq=903.000000 if_freq=28.000000 is_valid=1",
        "xvtr 7 name=P", "xvtr 8 name=144A rf_freq=144.000000 if_freq=28.000000 is_valid=1",
        "xvtr 9 name=144B rf_freq=144.000000 if_freq=28.000000 is_valid=1",
        "xvtr 4 rf_freq=-1296 is_valid=1", "xvtr 3 rf_freq=1e3 is_valid=1",
        "xvtr 2 name=\x01\x02 rf_freq=2304 is_valid=T",
    ]
    for line in lines:
        status(c, h, line)
    for i in range(10, 30):                        # more than the knob keeps
        status(c, h, f"xvtr {i} name=J{i} rf_freq={300 + i}.000000 if_freq=28.000000 is_valid=1")
    status(c, h, "xvtr 1 name=" + "L" * 9000 + " rf_freq=1300 is_valid=1")   # past a line's room
    log("transverters: junk sent")


def pick_band(mhz):
    """SmartSDR's direct entry (its guide, 31.2): the band the panadapter is
    on if it covers the frequency; else the latest used that does; else the
    first. None: no band, and the tune refused."""
    can = bands_for(mhz)
    if not can:
        return None
    here = (PAN["band"], PAN["xvtr"])
    if here in can:
        return here
    for b in reversed(RECENT):
        if b in can:
            return b
    return can[0]


def kvline(d, skip=()):
    return " ".join(f"{k}={v}" for k, v in d.items() if k not in skip)


def send(c, line):
    try:
        c.sendall((line + "\n").encode("latin-1"))
    except OSError:
        pass


def status(c, h, obj):
    send(c, f"S{h:08X}|{obj}")


def to_all(obj, exclude=None):
    with LOCK:
        for c, h in CLIENTS:
            if c is not exclude:
                status(c, h, obj)


def slice_status(keys=None):
    d = SLICE if keys is None else {k: SLICE[k] for k in keys}
    owner = STATION if ARGS.station else HANDLE0
    return f"slice 0 client_handle=0x{owner:08X} " + kvline(d)


def memory_status(m):
    return f"memory {m['idx']} " + kvline(m, ("idx",))


def transmits(why):
    """Where the slice's next over would go: its frequency and its TX offset."""
    f = float(SLICE["RF_frequency"]) + float(SLICE["tx_offset_freq"])
    log(f"transmits on {f:.6f} MHz ({why}: {SLICE['repeater_offset_dir']}, "
        f"tx_offset_freq {SLICE['tx_offset_freq']}, tone {SLICE['fm_tone_mode']} {SLICE['fm_tone_value']})")


def on_the_air(c, h, on):
    """Another station on the air, or not: as the interlock says it."""
    other = HANDLE0 + 0x100
    status(c, h, "interlock state=" + ("TRANSMITTING" if on else "READY") +
           f" tx_allowed=1 reason= source= tx_client_handle=0x{other if on else 0:08X}")
    log("another station " + ("on the air" if on else "back on receive"))


def apply_memory(c, h, seq, idx):
    m = next((m for m in MEMORIES if m["idx"] == idx), None)
    if m is None:
        send(c, f"R{seq}|5000002D|no such memory")
        return
    if ARGS.air_on_apply and not getattr(apply_memory, "aired", False):
        apply_memory.aired = True
        on_the_air(c, h, True)
        threading.Timer(1.0, on_the_air, (c, h, False)).start()
    if ARGS.refuse_apply:
        log(f"memory apply {idx}: refused (--refuse-apply)")
        send(c, f"R{seq}|50000016|mock: memory apply refused")
        return
    SLICE["RF_frequency"] = m["freq"]
    SLICE["mode"] = m["mode"]
    if m["rx_filter_low"] != "0" or m["rx_filter_high"] != "0":
        SLICE["filter_lo"], SLICE["filter_hi"] = m["rx_filter_low"], m["rx_filter_high"]
    SLICE["repeater_offset_dir"] = m["repeater"]
    SLICE["fm_repeater_offset_freq"] = m["repeater_offset"]
    SLICE["fm_tone_mode"] = m["tone_mode"]
    SLICE["fm_tone_value"] = m["tone_value"]
    # ...and tx_offset_freq left as it was, as the radio leaves it.
    log(f"memory apply {idx}: {m['freq']} MHz {m['mode']} \"{m['name'].replace(DEL, ' ')}\"")
    transmits(f"memory {idx} applied")
    send(c, f"R{seq}|0|")
    if not ARGS.quiet_apply:
        to_all(slice_status(["RF_frequency", "mode", "filter_lo", "filter_hi", "repeater_offset_dir",
                             "fm_repeater_offset_freq", "fm_tone_mode", "fm_tone_value"]))


def info(c, h, seq):
    """`info`, which the knob never sends: answered as a radio would -- its
    software_ver as --fw-version says -- and flagged."""
    v = ARGS.fw_version
    log(f"!!! 'info': the knob asked the radio's particulars (software_ver {v})")
    if v == "silent":
        return
    pairs = [f'model="{ARGS.model}"', 'chassis_serial="1919-1212-6600-0001"', 'name="Mock Flex"',
             'gps="Not Present"', "atu_present=0", "num_scu=2", "num_slice=4", "num_tx=1"]
    if v != "none":
        pairs.append(f"software_ver={v}")
    send(c, f"R{seq}|0|" + ",".join(pairs))


def forbidden(w):
    """What the knob must never send about its MIC profile: why, or None."""
    if w[0] == "profile":
        return "a profile command"
    if w[:2] == ["transmit", "set"]:
        return "a transmit setting (VOX, DAX, inhibit, ...)"
    if w[0] == "mic":
        return "a microphone setting"
    if w[0] == "xvtr":
        return "a transverter's setup (GitHub #52: never the knob's)"
    if w[:3] == ["display", "pan", "set"] and any(k.startswith("band=") for k in w[3:]):
        return "a band button (GitHub #52: the knob tunes, the radio picks the band)"
    return None


def profile_status(c, h):
    """--profile-status: the radio's MIC profiles, said unasked."""
    status(c, h, "profile mic list=" + "".join(n + "^" for n in MIC_PROFILES))
    status(c, h, "profile mic current=Default")
    log("profile mic list= and current=Default said, unasked (--profile-status)")

    def later():
        status(c, h, "profile mic current=VFO-Knob")
        log("profile mic current=VFO-Knob said, unasked (--profile-status)")
    threading.Timer(2.0, later).start()


def command(c, h, seq, cmd):
    w = cmd.split()
    ok = f"R{seq}|0|"
    if not w:
        send(c, ok)
    elif cmd.startswith(("xmit 1", "transmit tune 1", "atu start")):
        log(f"!!! '{cmd}': refused -- this mock never transmits")
        send(c, f"R{seq}|50000016|mock: never transmits")
    elif cmd == "ping":
        send(c, ok)
    elif cmd == "info":
        info(c, h, seq)
    elif forbidden(w):
        log(f"!!! '{cmd}': {forbidden(w)} -- refused")
        send(c, f"R{seq}|50000016|mock: not for the knob")
    elif cmd.startswith("client gui"):
        send(c, ok + (w[2] if len(w) > 2 else "00000000-0000-4000-8000-000000000000"))
        # The first station's connection, not a port probe's, dropped once.
        if ARGS.drop_after and not getattr(command, "dropping", False):
            command.dropping = True
            threading.Timer(ARGS.drop_after, drop, (c,)).start()
    elif cmd == "sub client all":
        if ARGS.station:
            status(c, h, f"client 0x{STATION:08X} connected local_ptt=1 client_id={STATION_ID} "
                         f"program=SmartSDR-Win station=thinkstation")
        send(c, ok)
    elif cmd == "sub slice all":
        send(c, ok)
        status(c, h, slice_status())
    elif cmd == "sub pan all":
        send(c, ok)
        owner = STATION if ARGS.station else HANDLE0
        status(c, h, f"display pan 0x40000000 client_handle=0x{owner:08X} x_pixels=50 y_pixels=20 "
                     f"center={SLICE['RF_frequency']} bandwidth=0.200000 rfgain=8 rxant=ANT1 waterfall=0x42000000 "
                     f"band={PAN['band']} xvtr={PAN['xvtr'].replace(' ', DEL)} "
                     f"ant_list=ANT1,ANT2,RX_A,RX_B,XVTA,XVTB")
    elif cmd == "sub xvtr all":
        send(c, ok)
        for idx, x in sorted(XVTRS.items()):
            status(c, h, xvtr_status(idx, x))
        if ARGS.xvtr_junk:
            xvtr_junk(c, h)
        log(f"transverters: {len(XVTRS)} sent")
    elif cmd == "sub tx all":
        send(c, ok)
        # The interlock as it is: another station's over, when there is one.
        if ARGS.air_on_connect and not getattr(command, "aired", False):
            command.aired = True
            on_the_air(c, h, True)
            threading.Timer(ARGS.air_on_connect, on_the_air, (c, h, False)).start()
        else:
            status(c, h, "interlock state=READY tx_allowed=1 reason= source= tx_client_handle=0x00000000")
        if ARGS.profile_status:
            profile_status(c, h)
    elif cmd == "sub meter all":
        send(c, ok)
        status(c, h, "meter 1.src=SLC#1.num=0#1.nam=LEVEL#1.unit=dBm#1.low=-150.0#1.hi=20.0")
    elif cmd == "sub atu all":
        send(c, ok)
        status(c, h, "atu status=NONE atu_enabled=0 memories_enabled=0 using_mem=0")
    elif cmd == "sub memories all":
        send(c, ok)
        for m in MEMORIES:
            status(c, h, memory_status(m))
        log(f"memories: {len(MEMORIES)} sent")
    elif cmd == "slice list":
        send(c, ok + "0")
    elif cmd.startswith("display pan rfgain_info"):
        send(c, ok + "-8,32,8")
    elif cmd.startswith("stream create type=remote_audio_rx"):
        send(c, ok + "0x04000008")
    elif cmd.startswith("stream create type=remote_audio_tx"):
        send(c, ok + "0x84000000")
    elif w[0] == "memory" and len(w) == 3 and w[1] == "apply":
        apply_memory(c, h, seq, int(w[2]))
    elif w[:2] == ["slice", "set"] and len(w) >= 4:
        send(c, ok)
        shift = False
        for kv in w[3:]:
            k, _, v = kv.partition("=")
            if k in ("rxant", "txant"):
                lst = SLICE["ant_list" if k == "rxant" else "tx_ant_list"].split(",")
                if v not in lst:
                    log(f"!!! slice set {k}={v}: not in the slice's list {lst}")
                log(f"{'receive' if k == 'rxant' else 'transmit'} antenna: {v}")
            elif k == "repeater_offset_dir":
                log(f"repeater offset: {v}")
                if v != v.lower():
                    log(f"!!! repeater_offset_dir={v}: FlexLib and AetherSDR send it in lower case")
            if k in ("repeater_offset_dir", "fm_repeater_offset_freq", "tx_offset_freq",
                     "fm_tone_mode", "fm_tone_value"):
                shift = True
            if k in SLICE:
                SLICE[k] = v.upper() if k in ("repeater_offset_dir", "fm_tone_mode") else v
        if shift:
            transmits("slice set")
        # The radio does not echo a client's own settings to it: to the others.
        to_all(f"slice 0 " + " ".join(w[3:]), exclude=c)
    elif w[:2] == ["slice", "tune"] and len(w) >= 4:
        band = pick_band(float(w[3]))
        if band is None:
            log(f"slice tune: {w[3]} MHz refused, no band there")
            send(c, f"R{seq}|5000000C|")
        else:
            SLICE["RF_frequency"] = f"{float(w[3]):.6f}"
            log(f"slice tune: {SLICE['RF_frequency']} MHz")
            transmits("slice tune")
            send(c, ok)
            # The others hear of it; the sender does not (flex_client.c).
            to_all(f"slice 0 RF_frequency={SLICE['RF_frequency']}", exclude=c)
            on_band(band)
    else:
        send(c, ok)
    if w and w[0] not in ("ping",):
        log(f"<- C{seq}|{cmd}")


def client_thread(c, addr):
    global HANDLE0
    with LOCK:
        h = HANDLE0 if not CLIENTS else HANDLE0 + len(CLIENTS)
        CLIENTS.append((c, h))
    log(f"client {addr[0]}:{addr[1]} connected, handle 0x{h:08X}")
    send(c, "V1.4.0.0")
    send(c, f"H{h:08X}")
    buf = b""
    try:
        while True:
            d = c.recv(4096)
            if not d:
                break
            buf += d
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                s = line.decode("latin-1").strip()
                if s.startswith("C") and "|" in s:
                    seq, cmd = s[1:].split("|", 1)
                    command(c, h, seq, cmd)
                elif s == "\x04":
                    log("goodbye byte")
    except OSError:
        pass
    with LOCK:
        CLIENTS[:] = [x for x in CLIENTS if x[0] is not c]
    log(f"client {addr[0]}:{addr[1]} gone")


def drop(c):
    log("dropped the knob's connection (--drop-after)")
    if ARGS.forget_xvtr >= 0 and XVTRS.pop(ARGS.forget_xvtr, None):
        log(f"transverter {ARGS.forget_xvtr} deleted while the knob is away (--forget-xvtr)")
    if ARGS.model_after_drop:
        ARGS.model = ARGS.model_after_drop
        log(f"the radio at this address is now a {ARGS.model} (--model-after-drop)")
    try:
        c.shutdown(socket.SHUT_RDWR)
    except OSError:
        pass


def discovery_packet(host, port):
    """A VITA-49 extension-data packet with a stream id and a class id --
    FlexRadio's OUI, packet class 0xFFFF -- and the radio's key=value text,
    NUL-padded to whole words, as SmartSDR sends it."""
    text = (f"discovery_protocol_version=3.0.0.2 model={ARGS.model} serial=1919-1212-6600-0001 "
            f"version=4.2.20.41343 nickname=Mock{DEL}Flex callsign=ON6URE ip={host} port={port} "
            f"status=Available inuse_ip= inuse_host= max_licensed_version=v4 radio_license_id=00 "
            f"fpc_mac= wan_connected=1 licensed_clients=2 available_clients=1 max_panadapters=4 "
            f"available_panadapters=3 max_slices=4 available_slices=3 "
            f"gui_client_ips=172.16.31.9 gui_client_hosts=thinkstation gui_client_programs=SmartSDR-Win "
            f"gui_client_stations=thinkstation gui_client_handles=0x31CE0037 min_software_version=3.0.0.0")
    payload = text.encode("latin-1")
    payload += b"\x00" * (-len(payload) % 4)
    words = 7 + len(payload) // 4
    count = discovery_packet.count = (getattr(discovery_packet, "count", -1) + 1) & 0xF
    # type 3 (extension data, stream id), class id present, TSI 3 (other), TSF 1 (sample count)
    hdr = struct.pack(">IIIIIQ", 0x38000000 | 0x00D00000 | count << 16 | words, 0x00000800,
                      0x00001C2D, 0x534CFFFF, 0, 0)
    return hdr + payload


def announce(to, port, api_host, api_port):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    ip = api_host if api_host not in ("0.0.0.0", "") else ARGS.ip
    log(f"announcing to {to}:{port} once a second, as 'Mock Flex' at {ip}:{api_port}")
    while True:
        s.sendto(discovery_packet(ip, api_port), (to, port))
        time.sleep(1.0)


def xvtr_changes():
    time.sleep(ARGS.xvtr_later)
    x = {"name": "2400", "rf": "2400", "if": "144", "lo": 2400.0, "hi": 2402.0, "valid": True,
         "rx_only": False, "order": 3}
    XVTRS[3] = x
    to_all(xvtr_status(3, x))
    log("transverter 3 added (2400)")
    first = min(XVTRS)
    XVTRS.pop(first)
    to_all(f"xvtr {first} in_use=0")
    log(f"transverter {first} removed")
    for idx, x in sorted(XVTRS.items()):
        if idx != 3:
            x["valid"] = False
            to_all(f"xvtr {idx} is_valid=0")
            log(f"transverter {idx} no longer valid")
            break


def changes():
    time.sleep(ARGS.change_after)
    MEMORIES[0]["name"] = "FT8" + DEL + "20m"
    to_all(f"memory 0 name={MEMORIES[0]['name']}")
    log("memory 0 renamed")
    m = mem(9, "21.074000", "FT8 15m", "DIGU", 0, 3000, "Digital")
    MEMORIES.append(m)
    to_all(memory_status(m))
    log("memory 9 added")
    MEMORIES[:] = [m for m in MEMORIES if m["idx"] != 4]
    to_all("memory 4 removed")
    log("memory 4 removed")


def main():
    global ARGS
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--host", default="127.0.0.1", help="the API's address (127.0.0.1)")
    p.add_argument("--port", type=int, default=4992, help="the API's port (4992)")
    p.add_argument("--announce", action="store_true", help="broadcast as a radio does")
    p.add_argument("--to", default="127.0.0.1", help="where to (127.0.0.1; 255.255.255.255 for the LAN)")
    p.add_argument("--to-port", type=int, default=4992, help="the discovery port (4992)")
    p.add_argument("--ip", default="127.0.0.1", help="the address announced when --host is 0.0.0.0")
    p.add_argument("--refuse-apply", action="store_true")
    p.add_argument("--air-on-apply", action="store_true")
    p.add_argument("--quiet-apply", action="store_true")
    p.add_argument("--change-after", type=float, default=0)
    p.add_argument("--profile-status", action="store_true")
    p.add_argument("--air-on-connect", type=float, default=0)
    p.add_argument("--drop-after", type=float, default=0)
    p.add_argument("--station", action="store_true")
    p.add_argument("--fw-version", default="4.2.20.41343")
    p.add_argument("--model", default="FLEX-6600")
    p.add_argument("--xvtr", action="append", default=[])
    p.add_argument("--xvtr-later", type=float, default=0)
    p.add_argument("--xvtr-junk", action="store_true")
    p.add_argument("--forget-xvtr", type=int, default=-1)
    p.add_argument("--model-after-drop", default="")
    ARGS = p.parse_args()
    for spec in ARGS.xvtr:
        idx, x = xvtr_spec(spec)
        XVTRS[idx] = x
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((ARGS.host, ARGS.port))
    srv.listen(4)
    port = srv.getsockname()[1]
    log(f"mock FlexRadio API on {ARGS.host}:{port}")
    if ARGS.announce:
        threading.Thread(target=announce, args=(ARGS.to, ARGS.to_port, ARGS.host, port), daemon=True).start()
    if ARGS.change_after:
        threading.Thread(target=changes, daemon=True).start()
    if ARGS.xvtr_later:
        threading.Thread(target=xvtr_changes, daemon=True).start()
    try:
        while True:
            c, addr = srv.accept()
            threading.Thread(target=client_thread, args=(c, addr), daemon=True).start()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    sys.exit(main())
