#!/usr/bin/env python3
"""The setup firmware's picker, out of main/app_main.c for ota_host.c: the
radios it was built with, the installer they share with the page's switch, and
the list itself, each as it stands there. app_main.c whole wants the board
under it.

  lift.py main/app_main.c setup_pick.inc

A piece that is not found exactly once is an error: it was renamed, and this
with it."""
import json
import os
import sys

INSTALL = "static void install_switch(const char *radio)\n{\n"
KNOWN = "static const struct { const char *radio, *name; bool beta; } FIRMWARES[] = {\n"
# Where a piece begins, where its last item does, and how that one ends.
PIECES = [(INSTALL, INSTALL, "\n}\n"),
          (KNOWN, KNOWN, "\n};\n"),
          ("#define FILL_MAX ", "static void setup_pick(void)\n{\n", "\n}\n")]


def main():
    src, out = sys.argv[1:]
    with open(src, encoding="utf-8") as f:
        text = f.read()
    got = []
    for first, last, end in PIECES:
        for mark in (first, last):
            if text.count("\n" + mark) != 1:
                sys.exit(f"{src}: {text.count(chr(10) + mark)} of {mark.strip()!r}, where there was one")
        at = text.index("\n" + first) + 1
        stop = text.index(end, text.index("\n" + last)) + len(end)
        got.append(f"#line {text.count(chr(10), 0, at) + 1} {json.dumps(os.path.abspath(src))}\n{text[at:stop]}")
    with open(out, "w", encoding="utf-8") as f:
        f.write("\n".join(got))


if __name__ == "__main__":
    main()
