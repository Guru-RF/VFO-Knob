#!/usr/bin/env python3
"""Draw the knob as animated SVG, for the README.

The face's geometry and palette are copied from components/ui/ui.c rather than
eyeballed, so these stay honest when the firmware changes: 360x360 round glass,
meter arc from 170 to 370 degrees at radius 170 with a 12 px band, and the same
colour blocks and background-coloured notches the device actually draws. The
readouts step through the same values as the bars, formatted the way the
firmware formats them.

Around the face is the body, to scale: Waveshare's drawing gives 66 mm across,
and the cover glass (~55 mm) and the 1.8" panel (45.7 mm, the 360 px) are
measured off the same drawing. Everything outside the body is annotation --
the scale the firmware draws as bare ticks, and the dimensions -- in a neutral
grey that reads on light and dark pages alike. Nothing is added to the glass
that the device does not show.
"""
import functools, math, os, re

CX = CY = 180
ARC_R0, ARC_ROT, ARC_SPAN = 170, 170, 200
BAND = 12
RC = ARC_R0 - BAND / 2                      # centreline of the band
SWR_ROT, SWR_SPAN = ARC_ROT, ARC_SPAN // 2 - 3
AUD_ROT, AUD_SPAN = ARC_ROT + ARC_SPAN // 2 + 3, ARC_SPAN // 2 - 3
PTT_TOP = 248
MIC_R = ARC_R0 - 22            # inner ring, the mic level
MIC_BAND = 5

BG, BG1, BG_TX = "#0F0F1A", "#1A2A3A", "#3A2A0E"
ACCENT, ACCENT_HI = "#00B4D8", "#00C8F0"
TEXT, TEXT2, LABEL, SUBTLE = "#C8D8E8", "#8EA8C0", "#506070", "#1A2330"
WARN, DANGER, TX_RED, TX_TEXT = "#FFB84D", "#FF4D4D", "#E01010", "#F0C890"
GREEN, DISABLED = "#4DD87A", "#3A4A5A"
# A Bluetooth device's battery (ui.c C_BATT_OK): the face's green -- but the
# Icoms' "green" is their meters' blue, so theirs is AetherSDR's.
BATT_OK = GREEN
RFG_GOLD = "#E9B61D"           # splash.h RFG_GOLD_HEX, the logo's gold
PWR = RFG_GOLD                 # the power bar wears it
FONT = "DejaVu Sans,Verdana,sans-serif"
# The frequency readout's own face: Hack (components/ui/font_hack_46.c),
# named first. Few viewers have it, so then its nearest kin -- DejaVu Sans
# Mono (Linux) and Menlo (Apple) grew from Bitstream Vera Sans Mono, as Hack
# did -- and Consolas (Windows), before whatever monospace face the browser
# falls back on, which can be a typewriter's Courier.
READOUT_FONT = "Hack,DejaVu Sans Mono,Menlo,Consolas,monospace"

RXZONES = [(-127, -121, "#1A6B47"), (-121, -109, "#1F7A52"),
           (-109,  -97, "#2F9E6A"), (-97,   -85, "#4DD87A"),
           (-85,   -73, "#9BD94A"), (-73,   -53, "#FFD24D"),
           (-53,   -33, "#FF9A3C"), (-33,   -13, "#FF4D4D")]
RXNOTCH = [-121, -109, -97, -85, -73, -53, -33]
RXTICKS = [(-121, 6, "S1"), (-109, 6, "S3"), (-97, 6, "S5"), (-85, 6, "S7"),
           (-73, 11, "S9"), (-53, 6, "+20"), (-33, 6, "+40"), (-13, 9, "+60")]
SWRZONES = [(1.0, 2.0, "#4DD87A"), (2.0, 2.5, "#FFB84D"), (2.5, 3.0, "#FF4D4D")]
# ui.c MIC_ZONE: AetherSDR's mic Level gauge, -40 to +10 dB.
MICZONES = [(-40, -10, "#4DD87A"), (-10, 0, "#FFB84D"), (0, 10, "#FF4D4D")]
# The Icom firmware's face (ui.c under VFO_RADIO_ICOM): the IC-705's own
# screen -- black, white digits, Icom blue, the S-meter blue up to S9 and red
# above it. use_palette() swaps a set in for the colours above; the drawing
# functions look them up when they are called.
PALETTES = {
    "aethersdr": dict(BG=BG, BG1=BG1, BG_TX=BG_TX, ACCENT=ACCENT, ACCENT_HI=ACCENT_HI,
                      TEXT=TEXT, TEXT2=TEXT2, LABEL=LABEL, SUBTLE=SUBTLE, WARN=WARN,
                      DANGER=DANGER, TX_RED=TX_RED, TX_TEXT=TX_TEXT, GREEN=GREEN, BATT_OK=GREEN,
                      DISABLED=DISABLED, PWR=PWR, RXZONES=RXZONES,
                      SWRZONES=SWRZONES, MICZONES=MICZONES),
    "icom": dict(BG="#000000", BG1="#141A24", BG_TX="#2A0508", ACCENT="#2F7BFF",
                 ACCENT_HI="#5A9BFF", TEXT="#FFFFFF", TEXT2="#C0C8D4",
                 LABEL="#707884", SUBTLE="#181C24", WARN="#FFB000", DANGER="#FF3030",
                 TX_RED="#E60012", TX_TEXT="#FFFFFF", GREEN="#3FA9FF", BATT_OK="#4DD87A",
                 DISABLED="#3A4048", PWR="#3FA9FF",
                 RXZONES=[(-127, -121, "#0D3B8C"), (-121, -109, "#1350B0"),
                          (-109,  -97, "#1A68D4"), (-97,   -85, "#2A86F2"),
                          (-85,   -73, "#46A8FF"), (-73,   -53, "#FF6A5A"),
                          (-53,   -33, "#FF4040"), (-33,   -13, "#E60012")],
                 SWRZONES=[(1.0, 2.0, "#3FA9FF"), (2.0, 2.5, "#FFB000"),
                           (2.5, 3.0, "#FF3030")],
                 MICZONES=[(-40, -10, "#3FA9FF"), (-10, 0, "#FFB000"),
                           (0, 10, "#FF3030")]),
    # The svxconnect firmware's face (ui.c under VFO_RADIO_SVXCONNECT):
    # svxconnect.app's ink and gold, green for connected. Its arc is the audio,
    # -60 to 0 dBFS, and these zones are in dBFS, not dBm.
    "svxconnect": dict(BG="#08090C", BG1="#13161D", BG_TX="#2A0C0C", ACCENT="#E5A823",
                       ACCENT_HI="#ECC34A", TEXT="#FFFFFF", TEXT2="#E2E8F0",
                       LABEL="#94A3B8", SUBTLE="#1B1F29", WARN="#D29922",
                       DANGER="#D13B3B", TX_RED="#D13B3B", TX_TEXT="#FFFFFF",
                       GREEN="#2EA043", BATT_OK="#2EA043", DISABLED="#475569", PWR="#E5A823",
                       RXZONES=[(-60, -48, "#1B5E2E"), (-48, -36, "#237A3B"),
                                (-36, -24, "#2EA043"), (-24, -18, "#35B35A"),
                                (-18, -12, "#9DBD3B"), (-12,  -6, "#D8C43A"),
                                ( -6,  -3, "#E08C33"), ( -3,   0, "#D13B3B")],
                       SWRZONES=[(1.0, 2.0, "#35B35A"), (2.0, 2.5, "#D8C43A"),
                                 (2.5, 3.0, "#D13B3B")],
                       MICZONES=[(-40, -10, "#35B35A"), (-10, 0, "#D8C43A"),
                                 (0, 10, "#D13B3B")]),
    # The multiflex firmware's face (ui.c under VFO_RADIO_MULTIFLEX): the
    # Maestro's -- black, white digits, Flex blue, a blue S-meter that turns
    # red over S9, power in green, TX a red badge.
    "multiflex": dict(BG="#000000", BG1="#0C1622", BG_TX="#2A0608", ACCENT="#2A9DF4",
                      ACCENT_HI="#62BBFF", TEXT="#FFFFFF", TEXT2="#C9D2DC",
                      LABEL="#7D8792", SUBTLE="#141C26", WARN="#FFB000",
                      DANGER="#F0302C", TX_RED="#E8262B", TX_TEXT="#FFFFFF",
                      GREEN="#43B649", BATT_OK="#43B649", DISABLED="#3A424C", PWR="#43B649",
                      RXZONES=[(-127, -121, "#0A3563"), (-121, -109, "#0F4C8A"),
                               (-109,  -97, "#1666B3"), (-97,   -85, "#1F82D9"),
                               (-85,   -73, "#2A9DF4"), (-73,   -53, "#F26A6A"),
                               (-53,   -33, "#EE4444"), (-33,   -13, "#E8262B")],
                      SWRZONES=[(1.0, 2.0, "#2A9DF4"), (2.0, 2.5, "#FFB000"),
                                (2.5, 3.0, "#F0302C")],
                      MICZONES=[(-40, -10, "#2A9DF4"), (-10, 0, "#FFB000"),
                                (0, 10, "#F0302C")]),
    # The ubersdr firmware's face (ui.c under VFO_RADIO_UBERSDR): UberSDR's
    # own dark theme, its S-meter red through yellow to green as UberSDR
    # colours it. It only receives, so its transmit colours are never shown.
    "ubersdr": dict(BG="#090C12", BG1="#141A25", BG_TX="#2A0C10", ACCENT="#08A2FB",
                    ACCENT_HI="#4DB4FF", TEXT="#DFE5EE", TEXT2="#8D99AD",
                    LABEL="#5C6779", SUBTLE="#1A2130", WARN="#F2B544",
                    DANGER="#F2646A", TX_RED="#F2646A", TX_TEXT="#FFFFFF",
                    GREEN="#45D69A", BATT_OK="#45D69A", DISABLED="#2F3B4E", PWR="#08A2FB",
                    RXZONES=[(-127, -121, "#F42525"), (-121, -109, "#F48C25"),
                             (-109,  -97, "#F4F425"), (-97,   -85, "#8CF425"),
                             (-85,   -73, "#25F425"), (-73,   -53, "#25F425"),
                             (-53,   -33, "#25F425"), (-33,   -13, "#25F425")],
                    SWRZONES=SWRZONES, MICZONES=MICZONES),
    # The kiwi firmware's face (ui.c under VFO_RADIO_KIWI): the KiwiSDR and
    # Web-888 page's own look -- black as its waterfall, its grey buttons,
    # its highlight yellow, its S-meter's lime bar from end to end. It only
    # receives, so its transmit colours are never shown.
    "kiwi": dict(BG="#000000", BG1="#373737", BG_TX="#2A0C0C", ACCENT="#FFFF50",
                 ACCENT_HI="#FFFF80", TEXT="#FFFFFF", TEXT2="#D3D3D3",
                 LABEL="#909090", SUBTLE="#262626", WARN="#FFA500",
                 DANGER="#FF3030", TX_RED="#FF3030", TX_TEXT="#FFFFFF",
                 GREEN="#00FF00", BATT_OK="#00FF00", DISABLED="#575757", PWR="#00FF00",
                 RXZONES=[(lo, hi, "#00FF00") for lo, hi in
                          ((-127, -121), (-121, -109), (-109, -97), (-97, -85),
                           (-85, -73), (-73, -53), (-53, -33), (-33, -13))],
                 SWRZONES=SWRZONES, MICZONES=MICZONES),
    # The openx6x00 firmware's face (ui.c under VFO_RADIO_OPENX6X00): the
    # X6100's own screen under OpenX6X00, its RF.Guru theme -- near-black,
    # gold for what is on, slate text, the S-meter slate up to S9 and green
    # to red over it, power in its electric blue.
    "openx6x00": dict(BG="#08090C", BG1="#13161D", BG_TX="#3A1414", ACCENT="#E5A823",
                      ACCENT_HI="#F2D886", TEXT="#F1F5F9", TEXT2="#CBD5E1",
                      LABEL="#94A3B8", SUBTLE="#1B1F29", WARN="#FBBF24",
                      DANGER="#F87171", TX_RED="#B91C1C", TX_TEXT="#FFFFFF",
                      GREEN="#34D399", BATT_OK="#34D399", DISABLED="#475569", PWR="#4F8BF5",
                      RXZONES=[(-127, -121, "#94A3B8"), (-121, -109, "#A2AFC3"),
                               (-109,  -97, "#B0BCCD"), (-97,   -85, "#BEC8D7"),
                               (-85,   -73, "#CBD5E1"), (-73,   -53, "#34D399"),
                               (-53,   -33, "#FBBF24"), (-33,   -13, "#F87171")],
                      SWRZONES=[(1.0, 2.0, "#34D399"), (2.0, 2.5, "#FBBF24"),
                                (2.5, 3.0, "#F87171")],
                      MICZONES=[(-40, -10, "#34D399"), (-10, 0, "#FBBF24"),
                                (0, 10, "#F87171")]),
    # The jupitersdr firmware's face (ui.c under VFO_RADIO_JUPITERSDR): Zeus
    # SDR's own screen -- near-black panels, its blue for what is selected,
    # its S-meter's amber bar warming to red over S9, TX in its red.
    "jupitersdr": dict(BG="#0E0E10", BG1="#222124", BG_TX="#2E1516", ACCENT="#5D88DB",
                       ACCENT_HI="#8FAEEA", TEXT="#F4F8FA", TEXT2="#C5C5C5",
                       LABEL="#8A8A8E", SUBTLE="#18181A", WARN="#E8A33D",
                       DANGER="#DE5952", TX_RED="#DE5952", TX_TEXT="#FFFFFF",
                       GREEN="#6FA866", BATT_OK="#6FA866", DISABLED="#48484A", PWR="#D2A76D",
                       RXZONES=[(-127, -121, "#5A4630"), (-121, -109, "#7A6040"),
                                (-109,  -97, "#9A7B52"), (-97,   -85, "#B89361"),
                                (-85,   -73, "#D2A76D"), (-73,   -53, "#E8A33D"),
                                (-53,   -33, "#EC8A36"), (-33,   -13, "#DE5952")],
                       SWRZONES=[(1.0, 2.0, "#D2A76D"), (2.0, 2.5, "#E8A33D"),
                                 (2.5, 3.0, "#DE5952")],
                       MICZONES=[(-40, -10, "#D2A76D"), (-10, 0, "#E8A33D"),
                                 (0, 10, "#DE5952")]),
}
# The phone firmware wears SVXConnect's face (ui.c SVX_LOOK), colours and all.
PALETTES["phone"] = PALETTES["svxconnect"]


def use_palette(name):
    globals().update(PALETTES[name])


# ui.c add_tx_ticks(): value, on-screen label, 0 grey / 1 amber / 2 red.
SWRTICKS = [(1.0, "1", 0), (1.5, None, 0), (2.0, "2", 1), (2.5, None, 2), (3.0, "3", 2)]
PWR_FS, PWR_PEGS = 100, [(10, "10"), (50, "50"), (100, "100")]   # the 100 W range

# --- the body, in face pixels ---------------------------------------------
MM = 360 / 45.72                # the panel: 1.8 inches across is 360 px
BODY_R = 33.0 * MM              # 66 mm
GLASS_R = 27.5 * MM             # cover glass, off Waveshare's drawing
MARGIN = 46                     # room for the scale around the body
DIM_H = 58                      # room for the dimension line underneath
SIZE = 2 * (BODY_R + MARGIN)
OX = OY = SIZE / 2              # the face's centre on the canvas
ANNOT = "#8A94A6"               # annotation: legible on white and on #0d1117
ANNOT_HOT = "#E0902A"


def smeter_frac(dbm):
    dbm = max(-127.0, min(-13.0, dbm))
    return (0.6 * (dbm + 127) / 54) if dbm <= -73 else (0.6 + 0.4 * (dbm + 73) / 60)


def smeter_text(dbm):
    """ui.c smeter_text(), to the letter."""
    if dbm >= -73:
        return f"S9+{int((dbm + 73) / 10) * 10}"
    return f"S{max(0, min(9, int((dbm + 127) / 6)))}"


def swr_frac(s):
    return max(0.0, min(1.0, (s - 1.0) / 2.0))


def mic_frac(db):
    return max(0.0, min(1.0, (db + 40.0) / 50.0))


def pt(deg, r, cx=CX, cy=CY):
    a = math.radians(deg)
    return cx + r * math.cos(a), cy + r * math.sin(a)


def arc_path(a0, a1, r):
    x0, y0 = pt(a0, r)
    x1, y1 = pt(a1, r)
    large = 1 if abs(a1 - a0) > 180 else 0
    sweep = 1 if a1 > a0 else 0
    return f"M{x0:.2f},{y0:.2f} A{r:.2f},{r:.2f} 0 {large} {sweep} {x1:.2f},{y1:.2f}"


def arc_len(a0, a1, r):
    return abs(math.radians(a1 - a0)) * r


def block(a0, a1, colour, inner="", r=RC, band=BAND):
    return (f'<path d="{arc_path(a0, a1, r)}" fill="none" stroke="{colour}" '
            f'stroke-width="{band}">{inner}</path>')


def notch(deg):
    x0, y0 = pt(deg, ARC_R0 - 13)
    x1, y1 = pt(deg, ARC_R0 + 1)
    return (f'<line x1="{x0:.2f}" y1="{y0:.2f}" x2="{x1:.2f}" y2="{y1:.2f}" '
            f'stroke="{BG}" stroke-width="3"/>')


def tick(deg, length, colour, width=2):
    r1 = ARC_R0 - 15
    x0, y0 = pt(deg, r1 - length)
    x1, y1 = pt(deg, r1)
    return (f'<line x1="{x0:.2f}" y1="{y0:.2f}" x2="{x1:.2f}" y2="{y1:.2f}" '
            f'stroke="{colour}" stroke-width="{width}" stroke-linecap="round"/>')


# --- the firmware's fonts ----------------------------------------------------

def number(s):
    """A C literal from a font file: decimal, or hex."""
    return int(s, 16) if s.lstrip("-").startswith("0x") else int(s)


class LvglFont:
    """An LVGL font as lv_font_conv writes it (a .c file) -- LVGL's own
    Montserrat, or one of components/ui/'s: each glyph's advance and the
    kerning between two, summed the way lv_text_get_width() sums them -- so
    a width here is the knob's, to the pixel."""

    def __init__(self, path):
        with open(path) as f:
            src = f.read()

        def array(name):
            body = re.search(r"\b" + name + r"\[\] = \{(.*?)\};", src, re.S).group(1)
            return [number(v) for v in re.findall(r"-?(?:0x[0-9a-fA-F]+|\d+)", body)]

        def field(name):
            return int(re.search(r"\." + name + r"\s*=\s*(-?\d+)", src).group(1))

        self.size = int(re.search(r"Size: (\d+) px", src).group(1))
        self.adv = [int(a) for a in re.findall(r"\.adv_w = (\d+)", src)]   # by glyph id, 1/16 px
        self.cmaps = []
        for m in re.finditer(r"\.range_start = (\d+), \.range_length = (\d+), \.glyph_id_start = (\d+),"
                             r"\s*\.unicode_list = (\w+), \.glyph_id_ofs_list = (\w+), "
                             r"\.list_length = \d+, \.type = LV_FONT_FMT_TXT_CMAP_(\w+)", src):
            start, length, gid0, codes, ofs, kind = m.groups()
            if kind not in ("FORMAT0_TINY", "FORMAT0_FULL", "SPARSE_TINY"):
                raise ValueError(f"{path}: a {kind} character map, not read here")
            self.cmaps.append((int(start), int(length), int(gid0),
                               array(codes) if codes != "NULL" else None,
                               array(ofs) if ofs != "NULL" else None))
        # Kerning by classes (--force-fast-kern-format), or none at all.
        kerned = "kern_left_class_mapping" in src
        self.left = array("kern_left_class_mapping") if kerned else None
        self.right = array("kern_right_class_mapping") if kerned else None
        self.pairs = array("kern_class_values") if kerned else None
        self.right_cnt = field("right_class_cnt") if kerned else 0
        self.kern_scale = field("kern_scale")
        self.line_height = field("line_height")
        self.base_line = field("base_line")

    def glyph(self, ch):
        """get_glyph_dsc_id(): the glyph of a character, 0 for none."""
        if not ch:
            return 0
        for start, length, gid0, codes, ofs in self.cmaps:
            rcp = ord(ch) - start
            if 0 <= rcp < length:
                if codes is not None:
                    return gid0 + codes.index(rcp) if rcp in codes else 0
                if ofs is not None:
                    # A FULL map's missing character is a 0 past its first.
                    return gid0 + ofs[rcp] if ofs[rcp] or not rcp else 0
                return gid0 + rcp
        return 0

    def advance(self, ch, nxt=""):
        """lv_font_get_glyph_width(): whole pixels, kerned against the next
        character; one the font lacks is LV_USE_FONT_PLACEHOLDER's box."""
        g = self.glyph(ch)
        if not g:
            return self.line_height // 2 + 2
        k, n = 0, self.glyph(nxt)
        if self.left and n and self.left[g] and self.right[n]:
            k = self.pairs[(self.left[g] - 1) * self.right_cnt + self.right[n] - 1]
        return (self.adv[g] + ((k * self.kern_scale) >> 4) + 8) >> 4

    def width(self, s, after=""):
        """lv_text_get_width(s), no letter space; `after` is what follows s
        in a longer text, for the last letter's kerning."""
        t = s + after
        return sum(self.advance(c, t[i + 1:i + 2]) for i, c in enumerate(s))


@functools.lru_cache(maxsize=None)
def hack():
    """The readout's font as the firmware has it: components/ui/font_hack_46.c."""
    return LvglFont(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                                 "components", "ui", "font_hack_46.c"))


def text(x, y, s, size, colour, weight=400, anchor="middle", extra="", inner="", family=None):
    return (f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" fill="{colour}" '
            f'font-family="{family or FONT}" font-weight="{weight}" text-anchor="{anchor}"'
            f'{extra}>{s}{inner}</text>')


def sweep_cover(a0, a1, values, dur, colour=SUBTLE, r=RC, band=BAND):
    """A track-coloured arc drawn backwards over the blocks, its dash length
    animated so the bar appears to fill and fall. The bar fills from a0, so
    pass the ends swapped for one that fills the other way."""
    L = arc_len(a0, a1, r)
    lens = " ; ".join(f"{L * (1 - v):.2f} {L + 10:.2f}" for v in values)
    # Open on the first value, so a renderer that ignores SMIL still shows a
    # meter with something in it rather than an empty track.
    first = L * (1 - values[0])
    return (f'<path d="{arc_path(a1, a0, r)}" fill="none" stroke="{colour}" '
            f'stroke-width="{band + 0.5}" stroke-dasharray="{first:.2f} {L + 10:.2f}">'
            f'<animate attributeName="stroke-dasharray" dur="{dur}" '
            f'repeatCount="indefinite" values="{lens}"/></path>')


def step_keys(n):
    """Key times for something that follows an n-keyframe bar: each step takes
    over halfway between two keyframes, so it names the one the bar is
    nearest to."""
    t = [k / (n - 1) for k in range(n)]
    return ";".join(f"{v:.4f}" for v in [0.0] + [(t[k] + t[k + 1]) / 2
                                                  for k in range(n - 1)])


def stepped(x, y, labels, dur, size, colour, weight=400, colours=None):
    """A readout that follows an animated bar.

    SMIL cannot animate text content, so every distinct string is stacked and
    shown in turn. The bar moves linearly between keyframes at k/(n-1); each
    label takes over halfway between two of them, so the text always names the
    keyframe the bar is nearest to."""
    n = len(labels)
    keys = step_keys(n)
    out = []
    seen = []
    for i, lab in enumerate(labels):
        key = (lab, colours[i] if colours else colour)
        if key in seen:
            continue
        seen.append(key)
        vals = ";".join("1" if (labels[j], colours[j] if colours else colour) == key
                        else "0" for j in range(n))
        out.append(text(x, y, lab, size, key[1], weight,
                        extra=f' opacity="{1 if i == 0 else 0}"',
                        inner=f'<animate attributeName="opacity" dur="{dur}" '
                              f'repeatCount="indefinite" calcMode="discrete" '
                              f'keyTimes="{keys}" values="{vals}"/>'))
    return "".join(out)


def cycling_digit(x, y, size, colour, digits, dur, weight=700, family=None, extra=""):
    """SMIL cannot animate text content, so stack the glyphs and cross-fade."""
    n = len(digits)
    out = []
    for i, d in enumerate(digits):
        vals, keys = [], []
        for k in range(n + 1):
            vals.append("1" if k % n == i else "0")
            keys.append(f"{k / n:.4f}")
        out.append(
            f'<text x="{x}" y="{y}" font-size="{size}" fill="{colour}" '
            f'font-family="{family or FONT}" font-weight="{weight}" '
            f'text-anchor="middle" opacity="{1 if i == 0 else 0}"{extra}>{d}'
            f'<animate attributeName="opacity" dur="{dur}" repeatCount="indefinite" '
            f'calcMode="discrete" values="{";".join(vals)}" '
            f'keyTimes="{";".join(keys)}"/></text>')
    return "".join(out)


# ui.c dig_place(): every digit a place DIG_PITCH wide -- Hack 46's advance --
# a separator DIG_SEPW; the underline DIG_PITCH - 6 wide under the step's.
DIG_PITCH, DIG_SEPW = 28, 12


def dig_places(ghz=False, ten=False):
    """ui.c dig_place(): the centres of the eight digits' places (s_dig_x)
    and of the two separators', below 1 GHz or from it (ghz) -- and from
    10 GHz (ten), the first place two digits wide, for the "10"."""
    seps = (3, 6) if ghz or ten else (2, 5)
    first = 2 * DIG_PITCH if ten else DIG_PITCH
    x = CX - (first + 7 * DIG_PITCH + 2 * DIG_SEPW) // 2
    digs, dots = [], []
    for i in range(8):
        w = first if i == 0 else DIG_PITCH
        digs.append(x + w // 2)
        x += w
        if i in seps:
            dots.append(x + DIG_SEPW // 2)
            x += DIG_SEPW
    return digs, dots


def readout(digits, cycle_idx=None, cycle_vals=None, dur="6s",
            colour=TEXT, sep_colour=LABEL, underline=None, after_colour=None,
            active_colour=None, ghz=False, ten=False):
    """Eight digits: three MHz with leading blanks, three kHz, two Hz. From
    1 GHz (ghz) four MHz, three kHz and the 100 Hz digit, the separators one
    along (ui.c dig_place); from 10 GHz (ten) the same, nine characters, the
    first place the "10". In Hack as the knob draws it (font_hack_46.c):
    each label centred on its place, its baseline where LVGL puts a label
    centred on y 170, and drawn as wide as Hack's advance whatever monospace
    face stands in for it. Digits after the active one "will roll" and are
    drawn in after_colour; the active one itself, when it is not animated, in
    active_colour."""
    f = hack()
    digs, dots = dig_places(ghz, ten)
    seps = (3, 6) if ghz or ten else (2, 5)
    digits = [digits[:2]] + list(digits[2:]) if ten else list(digits)
    base = 170 - f.line_height // 2 + f.line_height - f.base_line

    def glyph(x, ch, c):
        return text(x, base, ch, f.size, c, family=READOUT_FONT,
                    extra=f' textLength="{f.width(ch)}" lengthAdjust="spacingAndGlyphs"')

    out = []
    for i, cx in enumerate(digs):
        ch = digits[i]
        if i == cycle_idx and cycle_vals:
            out.append(cycling_digit(cx, base, f.size, ACCENT_HI, cycle_vals, dur, 400,
                                     READOUT_FONT, f' textLength="{f.width("0")}" '
                                     f'lengthAdjust="spacingAndGlyphs"'))
        elif ch.strip():
            late = after_colour and underline is not None and i > underline
            c = (active_colour if active_colour and i == underline
                 else after_colour if late else colour)
            out.append(glyph(cx, ch, c))
        if i in seps:
            out.append(glyph(dots[seps.index(i)], ".", sep_colour))
    if underline is not None:
        w = DIG_PITCH - 6
        out.append(f'<rect x="{digs[underline] - w // 2}" y="203" width="{w}" height="3" '
                   f'rx="1" fill="{ACCENT}"/>')
    return "".join(out)


def speaker(x, y, colour):
    """Font Awesome's volume-down, which is what LV_SYMBOL_VOLUME_MID draws;
    (x, y) is the left end of the baseline, 14 px type."""
    return (f'<g transform="translate({x:.1f},{y - 11:.1f})" fill="{colour}">'
            f'<path d="M0,3.5 h3 l4,-3.5 v11 l-4,-3.5 h-3 z"/>'
            f'<path d="M9,3 a3.2,3.2 0 0 1 0,5" fill="none" stroke="{colour}" '
            f'stroke-width="1.6" stroke-linecap="round"/></g>')


def microphone(x, y, colour):
    """Font Awesome's microphone, the glyph in components/ui/font_mic_14.c."""
    return (f'<g transform="translate({x:.1f},{y - 12:.1f})" fill="{colour}">'
            f'<rect x="2.5" y="0" width="5" height="8" rx="2.5"/>'
            f'<path d="M0.8,5.5 a4.2,4.2 0 0 0 8.4,0" fill="none" stroke="{colour}" '
            f'stroke-width="1.5" stroke-linecap="round"/>'
            f'<rect x="4.3" y="9.6" width="1.4" height="2.4"/>'
            f'<rect x="2.2" y="11.6" width="5.6" height="1.4" rx="0.7"/></g>')


def icon_readout(cx, y, icon, value, colour):
    """An LVGL label "<icon> 40" centred on cx: a 10-11 px glyph, a space, the
    digits."""
    w = 11 + 4 + 8.4 * len(value)
    x0 = cx - w / 2
    return icon(x0, y, colour) + text(x0 + 15, y, value, 14, colour, anchor="start")


def aux(agc, gain_caption, gain, gain_known=True):
    """AGC left of the S-unit readout and the front end's gain right of it,
    each a caption over its setting (ui.c AUX_DX); the gain greyed, with
    "--", while the radio does not report one."""
    dx = 72
    g_cap, g_val = (LABEL, TEXT2) if gain_known else (DISABLED, DISABLED)
    return (text(CX - dx, 83, "AGC", 14, LABEL) + text(CX - dx, 102, agc, 14, TEXT2)
            + text(CX + dx, 83, gain_caption, 14, g_cap)
            + text(CX + dx, 102, gain if gain_known else "--", 14, g_val))


def approx_width(s, size):
    """Montserrat's advance, roughly -- enough to set an icon beside a
    centred label the way LVGL lays out the whole line."""
    w = 0.0
    for c in s:
        w += 0.27 if c == " " else 0.62 if c.isdigit() else 0.70 if c.isupper() else 0.56
    return w * size


def bluetooth(x, y, colour, bg):
    """LV_SYMBOL_BLUETOOTH as Montserrat 20 has it: Font Awesome's bluetooth,
    the rune cut out of a rounded shield 15 x 21 px; (x, y) is the left end
    of the label's baseline, its box's top 18 px above. The rune is `bg`,
    the colour under the glyph, which shows through it on the device."""
    l, t = x + 1, y - 18                    # the shield's box
    cx, cy = l + 7.5, t + 10.5
    return (f'<path d="M{cx},{t} C{cx + 5.5},{t} {l + 15},{cy - 8} {l + 15},{cy} '
            f'C{l + 15},{cy + 8} {cx + 5.5},{t + 21} {cx},{t + 21} '
            f'C{cx - 5.5},{t + 21} {l},{cy + 8} {l},{cy} '
            f'C{l},{cy - 8} {cx - 5.5},{t} {cx},{t}Z" fill="{colour}"/>'
            f'<path transform="translate({cx - 4:.1f},{t + 2.5:.1f})" '
            f'd="M0,4 L7.5,11.5 L4,15.5 L4,0 L7.5,4 L0,11.5" fill="none" stroke="{bg}" '
            f'stroke-width="1.5"/>')


def headset_logo(colour, bg):
    """A Bluetooth headset connected (ui.c s_hs_bt): its logo, Montserrat 20,
    its box's top left at (CX + 126, PTT_TOP + 12) -- the slab's right end,
    on every face. `bg` is the slab's colour under it."""
    return bluetooth(CX + 126, PTT_TOP + 12 + 18, colour, bg)


# Font Awesome 5's volume-up, which LV_SYMBOL_VOLUME_MAX (U+F028) draws: its
# outline in the font's 576 x 512 units, the baseline 448 down.
VOLUME_UP = ("M215.03 71.05L126.06 160H24c-13.26 0-24 10.74-24 24v144c0 13.25 10.74 24 24 24h102.06"
             "l88.97 88.95c15.03 15.03 40.97 4.47 40.97-16.97V88.02c0-21.46-25.96-31.98-40.97-16.97z"
             "m233.32-51.08c-11.17-7.33-26.18-4.24-33.51 6.95-7.34 11.17-4.22 26.18 6.95 33.51 "
             "66.27 43.49 105.82 116.6 105.82 195.58 0 78.98-39.55 152.09-105.82 195.58-11.17 7.32"
             "-14.29 22.34-6.95 33.5 7.04 10.71 21.93 14.56 33.51 6.95C528.27 439.58 576 351.33 576 256"
             "S528.27 72.43 448.35 19.97zM480 256c0-63.53-32.06-121.94-85.77-156.24-11.19-7.14-26.03"
             "-3.82-33.12 7.46s-3.78 26.21 7.41 33.36C408.27 165.97 432 209.11 432 256s-23.73 90.03"
             "-63.48 115.42c-11.19 7.14-14.5 22.07-7.41 33.36 6.51 10.36 21.12 15.14 33.12 7.46"
             "C447.94 377.94 480 319.54 480 256zm-141.77-76.87c-11.58-6.33-26.19-2.16-32.61 9.45"
             "-6.39 11.61-2.16 26.2 9.45 32.61C327.98 228.28 336 241.63 336 256c0 14.38-8.02 27.72"
             "-20.92 34.81-11.61 6.41-15.84 21-9.45 32.61 6.44 11.66 21.05 15.8 32.61 9.45 28.23"
             "-15.55 45.77-45 45.77-76.88s-17.54-61.32-45.78-76.86z")


def speaker_glyph(x, y, colour):
    """LV_SYMBOL_VOLUME_MAX as Montserrat 20 has it: Font Awesome's volume-up,
    a speaker and its three waves, 23 x 19 px; (x, y) is the left end of the
    label's baseline, as bluetooth() takes it. Checked against LVGL's own
    rendering of it (tools/lvhost)."""
    return (f'<path transform="translate({x:.1f},{y - 17.5:.1f}) scale(0.0390625)" '
            f'd="{VOLUME_UP}" fill="{colour}"/>')


def speaker_logo(colour, under_answer=False):
    """A Bluetooth speaker connected (ui.c s_hs_bt): a speaker where a
    headset's logo is, its box's top left at (CX + 120, PTT_TOP + 12) -- 6 px
    left of the logo, so their right ends meet. Never red. On the
    telephone's slab split for a call ringing in, under ANSWER instead
    (CX + 78 - 11, PTT_TOP + 52)."""
    if under_answer:
        return speaker_glyph(CX + 78 - 11, PTT_TOP + 52 + 18, colour)
    return speaker_glyph(CX + 120, PTT_TOP + 12 + 18, colour)


# Font Awesome 5's battery, which LV_SYMBOL_BATTERY_EMPTY to _FULL (U+F244 to
# U+F240) draw: its outline in the font's 640 x 512 units, the baseline 448
# down, and in it a bar from x 96 -- none, a quarter, half, three quarters,
# or all of its 416 units.
BATTERY = ("M544 160v64h32v64h-32v64H64V160h480m16-64H48c-26.51 0-48 21.49-48 48v224"
           "c0 26.51 21.49 48 48 48h512c26.51 0 48-21.49 48-48v-16h8c13.255 0 24-10.745 24-24V184"
           "c0-13.255-10.745-24-24-24h-8v-16c0-26.51-21.49-48-48-48z")
BATTERY_BARS = (0, 128, 224, 320, 416)


def battery_glyph(x, y, pct, colour):
    """The battery a charge shows (ui.c batt_symbol): Montserrat 20's, to the
    nearest quarter, 25 x 13 px; (x, y) is the left end of the label's
    baseline, as speaker_glyph() takes it. Checked against LVGL's own
    rendering of it (tools/lvhost)."""
    q = 4 if pct >= 88 else 3 if pct >= 63 else 2 if pct >= 38 else 1 if pct >= 13 else 0
    bar = BATTERY_BARS[q]
    d = BATTERY + (f"M{96 + bar} 192H96v128h{bar}V192z" if bar else "")
    return (f'<path transform="translate({x:.1f},{y - 17.5:.1f}) scale(0.0390625)" '
            f'd="{d}" fill="{colour}"/>')


def battery_colour(pct):
    """ui.c batt_colour(): green from half the charge up, yellow under that,
    red at a fifth and below -- the face's own."""
    return BATT_OK if pct >= 50 else WARN if pct > 20 else DANGER


def battery_logo(pct, colour=None, speaker=False, under_answer=False):
    """A Bluetooth device's battery (ui.c s_hs_batt), at its charge: left of
    its logo, level with it, 4 px from where the logo's ink begins -- a
    headset's, 1 px into its box at CX + 126, or a speaker's, at CX + 120 or
    under ANSWER. In its charge's colour, or `colour`: white on the red
    slab."""
    x = CX + 78 - 11 if under_answer else CX + (120 if speaker else 127)
    y = PTT_TOP + (52 if under_answer else 12) + 18
    return battery_glyph(x - 4 - 25, y, pct, colour or battery_colour(pct))


# The knob's own battery (ui.c s_knob_batt): its label's box at KNOB_BATT_X,
# KNOB_BATT_Y -- the 25 px glyph centred, at the top of the arc.
KNOB_BATT_X, KNOB_BATT_Y = CX - 25 // 2, 37


def knob_battery(pct):
    """The knob's own battery at its charge, while it runs on it (ui.c
    knob_batt_show): a headset's glyph and colours, over the S-units, its ink
    41 to 53 px down -- Montserrat 20's baseline is 18 px under the label's
    top. Checked against LVGL's own rendering of it (tools/lvhost)."""
    return battery_glyph(KNOB_BATT_X, KNOB_BATT_Y + 18, pct, battery_colour(pct))


def microphone28(cx, top, colour, slash=False, bg="#000000"):
    """font_btmic_28's microphone (U+F130), or struck through (U+F131),
    centred on cx with its glyph's top at `top`: microphone() twice over."""
    s = f'<g transform="translate({cx - 10:.1f},{top:.1f}) scale(2)">{microphone(0, 12, colour)}</g>'
    if slash:
        # The stroke cuts the microphone, with a gap of the slab's colour
        # along it, as Font Awesome's microphone-slash does.
        s += (f'<line x1="{cx - 15:.1f}" y1="{top - 1:.1f}" x2="{cx + 15:.1f}" y2="{top + 27:.1f}" '
              f'stroke="{bg}" stroke-width="7" stroke-linecap="round"/>'
              f'<line x1="{cx - 15:.1f}" y1="{top - 1:.1f}" x2="{cx + 15:.1f}" y2="{top + 27:.1f}" '
              f'stroke="{colour}" stroke-width="3" stroke-linecap="round"/>')
    return s


def headset_slab(label="PTT", muted=False, raise_boom=False, tx=False, speaker=False, batt=None):
    """The PTT slab while a Bluetooth headset is connected (ui.c
    headset_slab): its own caption, as without a headset, and the headset's
    logo at its right end -- the accent; red while the headset has its
    microphone muted, which the knob will not key; white on the slab gone
    red on the air. With the boom arm as the PTT and the headset come with
    it down, a red RAISE BOOM button under the caption, its top at
    PTT_TOP + 48. With `speaker`, a Bluetooth speaker's: a speaker in the
    logo's place, never red, and no RAISE BOOM -- the knob's own microphone
    keys. With `batt`, the device's charge, its battery left of the logo:
    green, yellow or red by it, white on the red slab."""
    b = "" if batt is None else battery_logo(batt, "#FFFFFF" if tx else None, speaker=speaker)
    if speaker:
        return (ptt_slab(TX_RED, label, "#FFFFFF") + speaker_logo("#FFFFFF") + b if tx
                else ptt_slab(BG1, label, TEXT2) + speaker_logo(ACCENT) + b)
    if tx:
        s = ptt_slab(TX_RED, label, "#FFFFFF") + headset_logo("#FFFFFF", TX_RED) + b
    else:
        s = ptt_slab(BG1, label, TEXT2) + headset_logo(DANGER if muted else ACCENT, BG1) + b
    if raise_boom:
        pw, top = approx_width("RAISE BOOM", 20) + 36, PTT_TOP + 48
        s += (f'<rect x="{180 - pw / 2:.1f}" y="{top}" width="{pw:.1f}" height="34" rx="17" '
              f'fill="{TX_RED}"/>' + text(180, top + 6 + 18, "RAISE BOOM", 20, "#FFFFFF"))
    return s


def ptt_slab(fill, label, text_colour):
    """The slab carries a 2 px accent border along its top edge only. The
    label is Montserrat 28 in a box whose top is PTT_TOP + 14; that font's
    baseline sits 25 px down. "TX  REMOTE" has two spaces on the device."""
    return (f'<rect x="0" y="{PTT_TOP}" width="360" height="{360 - PTT_TOP}" '
            f'fill="{fill}"/>'
            f'<line x1="0" y1="{PTT_TOP + 1}" x2="360" y2="{PTT_TOP + 1}" '
            f'stroke="{ACCENT}" stroke-width="2"/>'
            + text(180, PTT_TOP + 14 + 25, label, 28, text_colour, 500,
                   extra=' xml:space="preserve"'))


# --- the body and the annotation around it ---------------------------------

def body_head(title):
    """Canvas, then the anodised bezel and the black cover glass. The face is
    drawn in its own 360 px coordinates, shifted onto the glass."""
    W, H = SIZE, SIZE + DIM_H
    return (
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W:.0f} {H:.0f}" '
        f'width="{W:.0f}" height="{H:.0f}" role="img" aria-label="{title}">'
        f'<title>{title}</title><defs>'
        f'<clipPath id="glass"><circle cx="180" cy="180" r="180"/></clipPath>'
        # Anodised aluminium: lit from the top left, the way the product
        # photographs are.
        f'<linearGradient id="alu" x1="0.15" y1="0.05" x2="0.85" y2="0.95">'
        f'<stop offset="0" stop-color="#4F8BF5"/><stop offset="0.45" stop-color="#2A5FDB"/>'
        f'<stop offset="1" stop-color="#16389A"/></linearGradient>'
        f'<linearGradient id="chamfer" x1="0.2" y1="0" x2="0.8" y2="1">'
        f'<stop offset="0" stop-color="#9CC0FF"/><stop offset="1" stop-color="#1B3F9E"/>'
        f'</linearGradient>'
        f'<linearGradient id="gloss" x1="0" y1="0" x2="0.6" y2="0.7">'
        f'<stop offset="0" stop-color="#FFFFFF" stop-opacity="0.10"/>'
        f'<stop offset="0.5" stop-color="#FFFFFF" stop-opacity="0"/></linearGradient>'
        f'<marker id="arrow" viewBox="0 0 10 10" refX="10" refY="5" markerWidth="8" '
        f'markerHeight="8" orient="auto-start-reverse"><path d="M0,1 L10,5 L0,9 z" '
        f'fill="{ANNOT}"/></marker>'
        f'</defs>'
        f'<circle cx="{OX:.1f}" cy="{OY:.1f}" r="{BODY_R:.1f}" fill="url(#alu)"/>'
        f'<circle cx="{OX:.1f}" cy="{OY:.1f}" r="{BODY_R - 1:.1f}" fill="none" '
        f'stroke="#0E2A74" stroke-width="2"/>'
        f'<circle cx="{OX:.1f}" cy="{OY:.1f}" r="{GLASS_R + 2.5:.1f}" fill="none" '
        f'stroke="url(#chamfer)" stroke-width="3" opacity="0.8"/>'
        f'<circle cx="{OX:.1f}" cy="{OY:.1f}" r="{GLASS_R:.1f}" fill="#060709"/>'
        f'<g transform="translate({OX - CX:.1f},{OY - CY:.1f})">'
        f'<g clip-path="url(#glass)">')


def face_end():
    """Closes the glass clip and the shift that body_head() opened."""
    return '</g></g>'


def body_tail():
    return (f'<circle cx="{OX:.1f}" cy="{OY:.1f}" r="{GLASS_R:.1f}" '
            f'fill="url(#gloss)"/>' + dimension() + '</svg>')


def outside(deg, lab, colour=ANNOT):
    """A scale mark carried out past the body: a short leader in line with the
    tick on the glass, and its value beyond it."""
    x0, y0 = pt(deg, BODY_R + 4, OX, OY)
    x1, y1 = pt(deg, BODY_R + 12, OX, OY)
    xt, yt = pt(deg, BODY_R + 26, OX, OY)
    return (f'<line x1="{x0:.1f}" y1="{y0:.1f}" x2="{x1:.1f}" y2="{y1:.1f}" '
            f'stroke="{colour}" stroke-width="1.5" stroke-linecap="round"/>'
            + text(xt, yt + 5, lab, 14, colour, 600))


def caption(deg, lab):
    """A word for a whole arc, set clear of the body. Anchored on the side
    away from it, or a centred caption leans back over the bezel."""
    c = math.cos(math.radians(deg))
    anchor = "start" if c > 0.3 else "end" if c < -0.3 else "middle"
    x, y = pt(deg, BODY_R + (26 if anchor == "middle" else 14), OX, OY)
    return text(x, y + 5, lab, 13, ANNOT, 400, anchor,
                extra=' font-style="italic"')


def dimension():
    """66 mm across, drawn the way Waveshare's outline drawing does it; the
    height rides along in the label because a top view cannot show it."""
    y = OY + BODY_R + 30
    xl, xr = OX - BODY_R, OX + BODY_R
    label = "Ø 66 mm · 22 mm high"
    half_gap = 86
    return (f'<g stroke="{ANNOT}" stroke-width="1.2">'
            # Started clear of the scale labels that sit just below the
            # horizontal on either side.
            f'<line x1="{xl:.1f}" y1="{OY + 70:.1f}" x2="{xl:.1f}" y2="{y + 7:.1f}"/>'
            f'<line x1="{xr:.1f}" y1="{OY + 70:.1f}" x2="{xr:.1f}" y2="{y + 7:.1f}"/>'
            f'<line x1="{OX - half_gap:.1f}" y1="{y:.1f}" x2="{xl:.1f}" y2="{y:.1f}" '
            f'marker-end="url(#arrow)"/>'
            f'<line x1="{OX + half_gap:.1f}" y1="{y:.1f}" x2="{xr:.1f}" y2="{y:.1f}" '
            f'marker-end="url(#arrow)"/></g>'
            + text(OX, y + 5, label, 14, ANNOT, 600))


# --- the two faces --------------------------------------------------------

def rx_face():
    s = [body_head("VFO-Knob receiving")]
    s.append(f'<circle cx="180" cy="180" r="180" fill="{BG}"/>')
    s.append(f'<path d="{arc_path(ARC_ROT, ARC_ROT + ARC_SPAN, RC)}" fill="none" '
             f'stroke="{SUBTLE}" stroke-width="{BAND}"/>')
    for lo, hi, col in RXZONES:
        s.append(block(ARC_ROT + smeter_frac(lo) * ARC_SPAN,
                       ARC_ROT + smeter_frac(hi) * ARC_SPAN, col))
    # A signal that rises through S9, peaks at S9+20 and fades back down to the
    # noise, the way a real one does. Starts and ends on the same value so the
    # loop has no seam.
    lvl = [-86, -80, -71, -61, -52, -58, -66, -79, -94, -108, -116, -104, -95, -86]
    s.append(sweep_cover(ARC_ROT, ARC_ROT + ARC_SPAN,
                         [smeter_frac(d) for d in lvl], "6s"))
    for d in RXNOTCH:
        s.append(notch(ARC_ROT + smeter_frac(d) * ARC_SPAN))
    for d, ln, _ in RXTICKS:
        col = TEXT2 if d == -73 else (WARN if d > -73 else LABEL)
        s.append(tick(ARC_ROT + smeter_frac(d) * ARC_SPAN, ln, col,
                      3 if d == -73 else 2))
    s.append(stepped(180, 83, [smeter_text(d) for d in lvl], "6s", 20, TEXT, 700))
    s.append(stepped(180, 103, [f"{d} dBm" for d in lvl], "6s", 14, LABEL))
    s.append(text(CX - 76, 129, "40m", 20, ACCENT))
    s.append(text(CX, 129, "LSB", 20, TEXT))
    s.append(text(CX + 76, 129, "2800", 20, TEXT2))
    # 7.161.73 -- three MHz digits with two blanked, three kHz, two Hz.
    s.append(readout("  7161" "73", cycle_idx=6,
                     cycle_vals=list("7890123456"), underline=6, after_colour=TEXT2))
    s.append(text(CX - 98, 227, "100 Hz", 20, ACCENT))
    # RIT is amber only when it is set; at zero it is greyed out.
    s.append(text(CX - 24, 227, "RIT 0", 14, DISABLED))
    s.append(icon_readout(CX + 42, 227, speaker, "40", TEXT2))
    s.append(icon_readout(CX + 104, 227, microphone, "100", TEXT2))
    s.append(ptt_slab(BG1, "PTT", TEXT2))
    s.append(face_end())
    # The device draws the S-meter scale as bare ticks -- labels at this
    # diameter collided with the band row -- so the values live out here.
    for d, _, lab in RXTICKS:
        s.append(outside(ARC_ROT + smeter_frac(d) * ARC_SPAN, lab,
                         ANNOT_HOT if d > -73 else ANNOT))
    s.append(body_tail())
    return "".join(s)


def tx_face():
    s = [body_head("VFO-Knob transmitting")]
    s.append(f'<circle cx="180" cy="180" r="180" fill="{BG_TX}"/>')
    s.append(f'<circle cx="180" cy="180" r="178" fill="none" stroke="{TX_RED}" '
             f'stroke-width="4"/>')
    # SWR across the left half.
    s.append(f'<path d="{arc_path(SWR_ROT, SWR_ROT + SWR_SPAN, RC)}" fill="none" '
             f'stroke="{SUBTLE}" stroke-width="{BAND}"/>')
    for lo, hi, col in SWRZONES:
        s.append(block(SWR_ROT + swr_frac(lo) * SWR_SPAN,
                       SWR_ROT + swr_frac(hi) * SWR_SPAN, col))
    swr = [1.3, 1.2, 1.4, 1.3, 1.2, 1.5, 1.3, 1.3]
    s.append(sweep_cover(SWR_ROT, SWR_ROT + SWR_SPAN, [swr_frac(v) for v in swr], "5s"))
    for v in (1.5, 2.0, 2.5):
        s.append(notch(SWR_ROT + swr_frac(v) * SWR_SPAN))
    # ui.c add_tx_ticks(): the SWR scale is numbered on the glass.
    for v, lab, kind in SWRTICKS:
        a = SWR_ROT + swr_frac(v) * SWR_SPAN
        col = DANGER if kind == 2 else WARN if kind == 1 else LABEL
        s.append(tick(a, 10 if lab else 6, col, 3 if lab else 2))
        if lab:
            x, y = pt(a, 128)
            s.append(text(x, y + 5, lab, 14, col))
    # Forward power across the right half, auto-ranged to 100 W, with the
    # range's pegs numbered on the glass the way pwr_set_range() does.
    s.append(f'<path d="{arc_path(AUD_ROT, AUD_ROT + AUD_SPAN, RC)}" fill="none" '
             f'stroke="{SUBTLE}" stroke-width="{BAND}"/>')
    pwr = [.87, .62, .88, .70, .95, .81, .55, .70, .87]
    # One colour all the way up, the RF.Guru logo's gold. (ui.c: C_BRAND)
    s.append(block(AUD_ROT, AUD_ROT + AUD_SPAN, PWR))
    s.append(sweep_cover(AUD_ROT, AUD_ROT + AUD_SPAN, pwr, "5s"))
    for w, _ in PWR_PEGS:
        if w < PWR_FS:
            s.append(notch(AUD_ROT + w / PWR_FS * AUD_SPAN))
    for w, lab in PWR_PEGS:
        a = AUD_ROT + w / PWR_FS * AUD_SPAN
        s.append(tick(a, 9, LABEL))
        x, y = pt(a, 128)
        s.append(text(x, y + 5, lab, 14, LABEL))
    # The mic level is a thin inner ring under the power bar, filling the
    # other way so two bars on the same side are not read as one quantity:
    # -40 dB at the bottom end, +10 dB at the top, green, amber from -10 and
    # red from 0, like the SWR band. (ui.c: MIC_ZONE)
    rc_mic = MIC_R - MIC_BAND / 2
    def mic_angle(db):
        return AUD_ROT + (1 - mic_frac(db)) * AUD_SPAN
    for lo, hi, col in MICZONES:
        s.append(block(mic_angle(lo), mic_angle(hi), col, r=rc_mic, band=MIC_BAND))
    mic = [-16, -9, -22, -3, -13, -26, -7, -15, -16]
    s.append(sweep_cover(AUD_ROT + AUD_SPAN, AUD_ROT, [mic_frac(v) for v in mic],
                         "5s", r=rc_mic, band=MIC_BAND))
    # Both readouts follow their bars. SWR is coloured by its zone, power in
    # the transmit text colour with the auto-range's full scale beside it.
    s.append(stepped(180, 83, [f"SWR {v:.1f}" for v in swr], "5s", 20, TEXT, 700,
                     colours=[DANGER if v >= 2.5 else WARN if v >= 2.0 else TEXT
                              for v in swr]))
    s.append(stepped(180, 103, [f"PWR {round(f * PWR_FS)}W / {PWR_FS}W" for f in pwr],
                     "5s", 14, TX_TEXT))
    s.append(text(CX - 76, 129, "40m", 20, ACCENT))
    s.append(text(CX, 129, "LSB", 20, TEXT))
    s.append(text(CX + 76, 129, "2800", 20, TEXT2))
    s.append(readout("  7161" "73", colour=TX_TEXT, underline=6))
    s.append(text(CX - 98, 227, "100 Hz", 20, ACCENT))
    s.append(text(CX - 24, 227, "RIT 0", 14, DISABLED))
    s.append(icon_readout(CX + 42, 227, speaker, "40", TEXT2))
    s.append(icon_readout(CX + 104, 227, microphone, "100", TEXT2))
    # Solid red while we are transmitting: "TX" in ui.c.
    s.append(ptt_slab(TX_RED, "TX", "#FFFFFF"))
    s.append(face_end())
    # The glass numbers the whole watts and SWR; the half-steps it leaves as
    # bare ticks are named out here, and so is each arc.
    for v, lab, kind in SWRTICKS:
        if not lab:
            s.append(outside(SWR_ROT + swr_frac(v) * SWR_SPAN, f"{v:.1f}",
                             ANNOT_HOT))
    # Up where the canvas has room: beside the body there are only ~46 px.
    s.append(caption(SWR_ROT + SWR_SPAN * 0.50, "SWR"))
    s.append(caption(AUD_ROT + AUD_SPAN * 0.12, "power"))
    s.append(caption(AUD_ROT + AUD_SPAN * 0.47, "mic, inner ring"))
    s.append(body_tail())
    return "".join(s)


def main():
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out = os.path.join(here, "docs")
    os.makedirs(out, exist_ok=True)
    for name, svg in (("display-rx.svg", rx_face()), ("display-tx.svg", tx_face())):
        with open(os.path.join(out, name), "w") as f:
            f.write(svg)
        print(f"{name}: {len(svg)} bytes")


if __name__ == "__main__":
    main()
