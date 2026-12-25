#!/usr/bin/env python3
"""The firmwares no longer made (RETIRED, tools/release.sh): out of every list
and never released again, their channels left as they were last published, and
the knobs that still run one left in peace.

 The release: tools/release.sh itself, in a repository made for the run, its
 origin a directory beside it; the build and the signing only say that they
 were called
  refused     a retired radio, staged or pushed: before a key, a tag or a
              build is looked for, and nothing written
  putback     one back in NAMES, or in BETA: no release of any radio's, nor of
              the second chip's, and as early
  release     the setup firmware's takes them off the list at once: the other
              rows and the second chip's as they were, nothing else touched
  next        ...and so it stays with another radio's release after it

 The knobs, on what that release published (ota_host: components/ota, and the
 setup firmware's picker)
  runs        one on a retired firmware finds itself up to date, and nothing
              is written; an older one is offered its own last, and no other's
  leaves      ...goes to the setup firmware or a radio's, and its owner's copy
              of the image still installs
  dial        the setup firmware's list: every radio, each its own image, and
              no retired one; none put on the card
  fallback    ...and with no list to be had, of the radios it was built with
  oldcard     a card filled before: without the server the owner's copy still
              installs, until a list read since has it off
  wrong       what is no radio, is not published, holds another's image or is
              not whole: refused, and the knob starts what it ran

 The tree
  lists       the build's radios, the release's, the setup firmware's own and
              the page's: none retired, nor anything made for one; the names
              their settings had stay taken

  retired.py --root . --radio ota_host_radio --setup ota_host_setup [--only a,b]

No network and no key: what stands for a signature says so in ota_host.c."""
import argparse
import hashlib
import io
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile

ARGS = None
FAILS = []
GONE = {"tailchaser": "TailChaser", "tctag": "TailChaser Tag"}
GONE_BETA = {"tctag"}
# The branch before: each channel's images as of 2026-12-25, the last one
# its manifest's; "1.35.0" for those not here.
IMAGES = {"icom": ["1.35.0", "1.37.3"], "icombt": ["1.35.0", "1.37.2"], "multiflex": ["1.35.0", "1.36.0"],
          "svxconnect": ["1.35.0", "1.37.2"], "ais": ["1.36.0", "1.37.1"],
          "tailchaser": ["1.27.0", "1.28.0", "1.32.0", "1.34.0", "1.35.0"],
          "tctag": ["1.30.0", "1.32.0", "1.34.0", "1.35.0"]}


def check(ok, what, more=""):
    if not ok:
        FAILS.append(what)
        print(f"FAILED: {what}{': ' if more != '' else ''}{more}", flush=True)


def read(*path):
    with open(os.path.join(ARGS.root, *path), encoding="utf-8") as f:
        return f.read()


def tables():
    """release.sh's NAMES, BETA and RETIRED."""
    sh = read("tools", "release.sh")
    return (json.loads(re.search(r"^NAMES='(.*?)'$", sh, re.M | re.S)[1]),
            json.loads(re.search(r"^BETA='(.*?)'$", sh, re.M | re.S)[1]),
            re.search(r'^RETIRED="(.*?)"$', sh, re.M)[1].split())


def image(project, version, chip=9):
    """An image by its form: header, segment, description, filling, and a last
    sector with what a signature's begins with, a hash of the rest (ota_host.c)."""
    b = struct.pack("<BBBBIB3sHBHH4sB", 0xE9, 1, 2, 0x4F, 0x40374000, 0xEE, b"", chip, 0, 300, 399, b"", 1)
    b += struct.pack("<II", 0x3C000020, 8192)
    b += struct.pack("<II8s32s32s16s16s32s32s80s", 0xABCD5432, 0, b"", b"v" + version.encode(), project.encode(),
                     b"12:00:00", b"Dec 25 2026", b"v5.5", hashlib.sha256((project + version).encode()).digest(), b"")
    b += hashlib.sha256(b).digest() * 512
    b = b[:len(b) // 4096 * 4096]
    return b + (b"\xe7\x02\0\0" + hashlib.sha256(b).digest()).ljust(4096, b"\xff")


def channel(radio, versions):
    """A channel's files: every image, and the last one's manifest."""
    project = "vfo-knob-" + radio
    out = {f"{project}-{v}.bin": image(project, v, 0 if radio == "companion" else 9) for v in versions}
    last = out[f"{project}-{versions[-1]}.bin"]
    m = {"project": project, "version": versions[-1], "file": f"{project}-{versions[-1]}.bin",
         "sha256": hashlib.sha256(last).hexdigest()}
    if radio == "companion":
        m["app_sha256"] = last[176:208].hex()
    m["size"] = len(last)
    out["manifest.json"] = (json.dumps(m, indent=2) + "\n").encode()
    return out


class Repo:
    """The project as far as a release needs it, its origin, and the firmware
    branch there as it was before."""

    def __init__(self, tmp):
        self.tmp, self.work, self.origin = tmp, os.path.join(tmp, "knob"), os.path.join(tmp, "origin.git")
        self.calls, self.images = os.path.join(tmp, "calls"), os.path.join(tmp, "images")
        self.names, self.beta, self.retired = tables()
        for d in ("knob/tools", "images", "bin", "t", "idf/components/nvs_flash/nvs_partition_generator"):
            os.makedirs(os.path.join(tmp, d))
        self.env = {"PATH": os.path.join(tmp, "bin") + os.pathsep + os.environ["PATH"], "HOME": tmp, "LC_ALL": "C",
                    "TMPDIR": os.path.join(tmp, "t"), "IDF_PATH": os.path.join(tmp, "idf"), "CALLS": self.calls,
                    "IMAGES": self.images, "PYTHONDONTWRITEBYTECODE": "1", "GIT_CONFIG_GLOBAL": "/dev/null",
                    "GIT_CONFIG_SYSTEM": "/dev/null", "GIT_AUTHOR_NAME": "test", "GIT_AUTHOR_EMAIL": "test@localhost",
                    "GIT_COMMITTER_NAME": "test", "GIT_COMMITTER_EMAIL": "test@localhost"}
        self.script("bin/idf.py", """#!/bin/sh
echo "idf.py $*" >>"$CALLS"
while [ $# -gt 0 ]; do case $1 in -B) b=$2; shift;; VFO_RADIO=*) r=${1#*=};; esac; shift; done
mkdir -p "$b/bootloader" "$b/partition_table" && cp "$IMAGES/vfo-knob-$r.bin" "$b/" && : >"$b/CMakeCache.txt"
echo a bootloader >"$b/bootloader/bootloader.bin"; echo a table >"$b/partition_table/partition-table.bin"
""")
        self.script("bin/espsecure.py", '#!/bin/sh\necho "espsecure.py $1" >>"$CALLS"\necho verification successful\n')
        self.script("idf/components/nvs_flash/nvs_partition_generator/nvs_partition_gen.py",
                    'import sys\nopen(sys.argv[3], "wb").write(bytes(int(sys.argv[4], 0)))\n')
        # What the repository tracks of it, and beside that, untracked, a file
        # with the key's name and nothing of a key.
        shutil.copy(os.path.join(ARGS.root, "tools", "release.sh"), os.path.join(self.work, "tools"))
        with open(os.path.join(self.work, ".gitignore"), "w") as f:
            f.write("build_*/\nfirmware/\nota_signing_key.pem\n")
        for r in [*self.names, *GONE]:
            with open(os.path.join(self.work, "sdkconfig." + ("usbnet" if r == "aethersdr" else r)), "w") as f:
                f.write("# " + r + "\n")
        self.git("init", "-q", "--bare", self.origin, at=tmp)
        self.git("init", "-q", "-b", "main")
        self.git("remote", "add", "origin", self.origin)
        self.git("add", "-A")
        with open(os.path.join(self.work, "ota_signing_key.pem"), "w") as f:
            f.write("a stand-in: no key\n")
        self.git("commit", "-q", "-m", "the project")
        self.publish()

    def script(self, name, text):
        with open(os.path.join(self.tmp, name), "w") as f:
            f.write(text)
        os.chmod(os.path.join(self.tmp, name), 0o755)

    def git(self, *args, at=None, raw=False):
        out = subprocess.run(["git", *args], cwd=at or self.work, env=self.env, check=True,
                             stdout=subprocess.PIPE).stdout
        return out if raw else out.decode().strip()

    def publish(self):
        """The firmware branch before: the retired two on the list, as each
        release then wrote it, before the setup firmware's row."""
        seed = os.path.join(self.tmp, "seed")
        order = [r for r in self.names if r != "setup" and r not in GONE] + list(GONE) + ["setup"]
        rows = []
        for r in order + ["companion"]:
            files = channel(r, IMAGES.get(r, ["1.35.0"]))
            os.makedirs(os.path.join(seed, "firmware", r))
            for name, data in files.items():
                with open(os.path.join(seed, "firmware", r, name), "wb") as f:
                    f.write(data)
            m = json.loads(files["manifest.json"])
            if r != "companion":
                beta = {"beta": True} if r in GONE_BETA or r in self.beta else {}
                rows.append({"radio": r, "name": {**self.names, **GONE}[r], "version": m["version"], **beta})
        self.before = {"firmwares": rows,
                       "companion": {k: m[k] for k in ("version", "file", "sha256", "size", "app_sha256")}}
        with open(os.path.join(seed, "firmware", "index.json"), "w") as f:
            f.write(json.dumps(self.before, separators=(",", ":")) + "\n")
        self.git("init", "-q", "-b", "firmware", seed, at=self.tmp)
        self.git("add", "-A", at=seed)
        self.git("commit", "-q", "-m", "as published", at=seed)
        self.git("push", "-q", self.origin, "firmware", at=seed)

    def head(self):
        return self.git("rev-parse", "firmware", at=self.origin)

    def tree(self, rev, name):
        """What the branch holds at a commit, as a directory."""
        out = os.path.join(self.tmp, name)
        with tarfile.open(fileobj=io.BytesIO(self.git("archive", rev, at=self.origin, raw=True))) as t:
            t.extractall(out, filter="data")
        return out

    def run(self, radio, version, *args, at=None):
        """tools/release.sh: its exit status, what it said, what it called."""
        open(self.calls, "w").close()
        p = subprocess.run(["bash", "tools/release.sh", version, *args], cwd=at or self.work, timeout=60, text=True,
                           env={**self.env, "RADIO": radio}, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        with open(self.calls) as f:
            return p.returncode, p.stdout, f.read()

    def release(self, radio, version):
        """...tagged and built first, as a release is."""
        with open(os.path.join(self.images, f"vfo-knob-{radio}.bin"), "wb") as f:
            f.write(image("vfo-knob-" + radio, version))
        self.git("commit", "-q", "--allow-empty", "-m", "v" + version)
        self.git("tag", "v" + version)
        rc, said, _ = self.run(radio, version, "--push")
        check(rc == 0 and "WARNING" not in said, f"{radio} {version} is released", said[-600:])
        return json.loads(self.git("show", "firmware:firmware/index.json", at=self.origin))


class Knob:
    """One run of ota_host: a knob, and what came of it."""

    def __init__(self, server, card, radio, version, *what, setup=False):
        p = subprocess.run([ARGS.setup if setup else ARGS.radio, server or "-", card or "-", "vfo-knob-" + radio,
                            "v" + version, *what], timeout=60, text=True, stdout=subprocess.PIPE,
                           stderr=subprocess.PIPE)
        self.said = p.stdout
        check(p.returncode == 0, f"ota_host {radio} {' '.join(what)}", p.stderr[-1500:] if p.returncode else "")
        lines = [ln.split("\t") for ln in p.stdout.splitlines()]
        self.asked = [ln[1] for ln in lines if ln[0] == "GET"]
        self.erased = any(ln[0] == "ERASE" for ln in lines)
        self.starts = next((tuple(ln[1:]) for ln in lines if ln[0] == "BOOT"), None)
        self.choices = [tuple(ln[1:]) for ln in lines if ln[0] == "CHOICE"]
        self.status = next((ln[1:] for ln in lines if ln[0] == "STATUS"), ["", "", "", ""])

    def untouched(self):
        return not self.erased and self.starts is None


def published(server, radio):
    """What a knob that installs a channel's last then starts."""
    with open(os.path.join(server, "firmware", radio, "manifest.json")) as f:
        m = json.load(f)
    return ("vfo-knob-" + radio, "v" + m["version"], m["sha256"])


# ------------------------------------------------------------- the release

def t_refused(r):
    bare = os.path.join(r.tmp, "bare")                 # no key, no overlay, no repository
    os.makedirs(os.path.join(bare, "tools"))
    shutil.copy(os.path.join(ARGS.root, "tools", "release.sh"), os.path.join(bare, "tools"))
    was = r.head()
    check(set(GONE) <= set(r.retired), "RETIRED has them", r.retired)
    for gone in r.retired:
        for at in (bare, r.work):                      # ...and with all of them there
            for push in ([], ["--push"]):
                rc, said, calls = r.run(gone, "1.37.4", *push, at=at)
                check(rc != 0 and f"{gone} is retired" in said and said.count("\n") == 1,
                      f"{gone} {push} is refused, and says why", (rc, said))
                check(not calls and not os.path.exists(os.path.join(at, "firmware")),
                      f"{gone}: nothing built or staged", calls)
    check(r.head() == was, "the branch as it was")


def t_putback(r):
    path, was = os.path.join(r.work, "tools", "release.sh"), r.head()
    with open(path) as f:
        text = f.read()
    for table, gone in (("NAMES='{", '"tctag": "TailChaser Tag", '), ("BETA='[", '"tailchaser", ')):
        with open(path, "w") as f:
            f.write(text.replace(table, table + gone, 1))
        for radio in ("setup", "icom", "companion"):
            rc, said, calls = r.run(radio, "1.37.4", "--push")
            check(rc != 0 and "in NAMES or BETA, and RETIRED" in said and said.count("\n") == 1 and not calls,
                  f"{gone.split()[0]} back in {table[:-3]}: {radio} is refused, by that and at once", (rc, said, calls))
    with open(path, "w") as f:
        f.write(text)
    check(r.head() == was, "the branch as it was")


def t_release(r):
    was = r.head()
    index = r.release("setup", "1.37.4")
    want = [dict(f, version="1.37.4") if f["radio"] == "setup" else f for f in r.before["firmwares"]
            if f["radio"] not in GONE]
    check(index["firmwares"] == want and [f["radio"] for f in index["firmwares"]] == list(r.names),
          "the other rows, in their order, as they were", index["firmwares"])
    check(index["companion"] == r.before["companion"], "the second chip's as it was")
    changed = r.git("diff-tree", "-r", "--name-status", "--no-commit-id", was, r.head(), at=r.origin).splitlines()
    s = "firmware/setup/"
    check(changed == ["M\tfirmware/index.json", f"A\t{s}bench/bootloader.bin", f"A\t{s}bench/manifest.json",
                      f"A\t{s}bench/partition-table.bin", f"A\t{s}bench/sdwipe.bin", f"M\t{s}manifest.json",
                      f"A\t{s}vfo-knob-setup-1.37.4.bin"], "nothing else on the branch changed", changed)
    check(r.git("rev-parse", "firmware^", at=r.origin) == was, "one commit on what was there")


def t_next(r):
    index = r.release("icom", "1.37.5")
    versions = {f["radio"]: f["version"] for f in index["firmwares"]}
    check(list(versions) == list(r.names) and not set(GONE) & set(versions), "still off the list", versions)
    check(versions["icom"] == "1.37.5" and versions["setup"] == "1.37.4", "the versions are the manifests'", versions)


# --------------------------------------------------------------- the knobs

def t_runs(r):
    for gone in GONE:
        k = Knob(r.now, None, gone, "1.35.0", "check")
        check(k.status == ["ok", "up to date", "1.35.0 is the latest release", ""], f"{gone}: up to date", k.said)
        check(k.asked == [f"firmware/{gone}/manifest.json", "firmware/companion/manifest.json"],
              f"{gone}: asks for its own channel, and its second chip's", k.asked)
        check(k.untouched() and Knob(r.now, None, gone, "1.35.0", "update").untouched(), f"{gone}: nothing written")
        k = Knob(r.now, None, gone, IMAGES[gone][0], "check")
        check(k.status[1:] == ["idle", "1.35.0 is available", "newer"] and k.untouched(), f"an older {gone} is told",
              k.said)
        k = Knob(r.now, None, gone, IMAGES[gone][0], "update")
        check(k.starts == published(r.now, gone), f"...and installs its own last {gone}", k.said)


def t_leaves(r):
    for gone in GONE:
        for to in ("setup", "svxconnect"):
            k = Knob(r.now, None, gone, "1.35.0", "switch", to)
            check(k.starts == published(r.now, to), f"{gone} to {to}", k.said)
        img = os.path.join(r.now, "firmware", gone, f"vfo-knob-{gone}-1.35.0.bin")
        k = Knob(None, None, "setup", "1.37.4", "upload", gone, img, setup=True)
        check(k.starts == published(r.now, gone), f"back to {gone}, its image given on the page", k.said)


def offered(k):
    return [c[1] for c in k.choices if c[0] == "INSTALL"]


def label(f):
    """A row of the list on the dial: as much of it as there is room for."""
    return f"{f['name']} {f['version']}"[:23]


def t_dial(r):
    card = os.path.join(r.tmp, "card")
    os.mkdir(card)
    rows = [f for f in r.index["firmwares"] if f["radio"] != "setup"]
    # On the list as it was before, both were there: what is looked for can be seen.
    k = Knob(r.then, None, "setup", "1.35.0", "pick", "", setup=True)
    check([n for n in offered(k) if n.startswith("TailChaser")] == ["TailChaser 1.35.0", "TailChaser Tag 1.35.0"],
          "before: both offered", k.said)
    for version in ("1.35.0", "1.37.4"):               # the setup firmware on the knob already, and this one
        k = Knob(r.now, card, "setup", version, "pick", "", setup=True)
        check(k.choices == [("INSTALL", label(f), "beta" if f.get("beta") else "") for f in rows]
              + [("WIFI", "Set up again", "")] and "TailChaser" not in k.said,
              f"setup {version}: every radio and no retired one", k.choices)
        check(k.untouched(), "nothing chosen, nothing written")
    have = {n[:-4] for n in os.listdir(card) if n.endswith(".BIN")}
    check(have == {n[:8].upper() for n in [*r.names, "companion"]}, "the card: every radio's and the second chip's",
          have)
    for f in rows:
        k = Knob(r.now, None, "setup", "1.35.0", "pick", label(f), setup=True)
        check(k.starts == published(r.now, f["radio"]) and k.status[0] == "restart", f"{f['name']} tapped", k.said)


def t_fallback(r):
    server = os.path.join(r.tmp, "noindex")
    shutil.copytree(r.now, server)
    os.remove(os.path.join(server, "firmware", "index.json"))
    k = Knob(server, None, "setup", "1.37.4", "pick", "", setup=True)
    names = [n.rsplit(" ", 1)[0] for n in offered(k)]
    check(len(names) > 15 and not [n for n in names if n not in r.names.values()], "the radios it was built with",
          names)
    check(not [a for a in k.asked if a.split("/")[1] in GONE], "...no retired one so much as asked for", k.asked)


def t_oldcard(r):
    card = os.path.join(r.tmp, "oldcard")
    os.mkdir(card)
    Knob(r.then, card, "setup", "1.35.0", "pick", "", setup=True)
    for name, gone in (("TailChaser 1.35.0", "tailchaser"), ("TailChaser Tag 1.35.0", "tctag")):
        k = Knob(None, card, "setup", "1.35.0", "pick", name, setup=True)
        check(k.starts == published(r.then, gone) and not k.asked, f"{name} from the card", k.said)
    Knob(r.now, card, "setup", "1.35.0", "pick", "", setup=True)
    k = Knob(None, card, "setup", "1.35.0", "pick", "TailChaser 1.35.0", setup=True)
    check("SAY\tnot offered\tTailChaser 1.35.0" in k.said and len(offered(k)) == len(r.names) - 1 and k.untouched(),
          "off the card's list too, once a new one was read", k.said)


def t_wrong(r):
    server = os.path.join(r.tmp, "wrong")
    shutil.copytree(r.now, server)
    ch = lambda radio, name: os.path.join(server, "firmware", radio, name)     # noqa: E731
    for radio in ("", "companion", "a-name-past-sixteen-letters"):
        k = Knob(r.now, None, "tailchaser", "1.35.0", "switch", radio)
        check(k.status[0] != "ok" and k.untouched() and not k.asked, f"'{radio}' is no radio", k.said)
    for radio in ("nosuchradio", "TAILCHASER", "../setup"):
        k = Knob(r.now, None, "tailchaser", "1.35.0", "switch", radio)
        check(k.status[2] == "no release published for this radio yet" and k.untouched(), f"{radio}: none there",
              k.said)
    k = Knob(r.now, None, "setup", "1.37.4", "pick", "TailChaser 1.35.0", setup=True)
    check("SAY\tnot offered\tTailChaser 1.35.0" in k.said and k.untouched(), "off the dial, it cannot be tapped",
          k.said)
    # A channel with another radio's image in it, its manifest agreeing.
    data = image("vfo-knob-icom", "1.37.3")
    for radio in ("weather", "tailchaser"):
        with open(ch(radio, "x.bin"), "wb") as f:
            f.write(data)
        with open(ch(radio, "manifest.json"), "w") as f:
            json.dump({"project": "vfo-knob-" + radio, "version": "1.99.0", "file": "x.bin",
                       "sha256": hashlib.sha256(data).hexdigest(), "size": len(data)}, f)
    k = Knob(server, None, "setup", "1.37.4", "switch", "weather", setup=True)
    check(k.status[2] == "the channel offered another radio's firmware" and k.untouched(), "Icom in Weather's", k.said)
    k = Knob(server, None, "tailchaser", "1.35.0", "update")
    check(k.status[2] == "the channel offered another radio's firmware" and k.untouched(), "...in a retired one's",
          k.said)
    # The same off a card, and an image changed on its way.
    card = os.path.join(r.tmp, "wrongcard")
    os.mkdir(card)
    shutil.copy(ch("weather", "x.bin"), os.path.join(card, "WEATHER.BIN"))
    shutil.copy(ch("weather", "manifest.json"), os.path.join(card, "WEATHER.JSN"))
    k = Knob(None, card, "setup", "1.37.4", "switch", "weather", setup=True)
    check(k.status[2] == "the SD card offered another radio's firmware" and k.starts is None, "...on the card", k.said)
    img = ch("clock", json.loads(open(ch("clock", "manifest.json")).read())["file"])
    with open(img, "r+b") as f:
        f.seek(5000)
        f.write(b"changed")
    k = Knob(server, None, "setup", "1.37.4", "switch", "clock", setup=True)
    check(k.status[2].startswith("update rejected") and k.starts is None, "an image changed on its way", k.said)
    for radio, name in (("tailchaser", ch("setup", "vfo-knob-setup-1.37.4.bin")),
                        ("setup", ch("companion", "vfo-knob-companion-1.35.0.bin"))):
        k = Knob(None, None, "tailchaser", "1.35.0", "upload", radio, name)
        check(k.status[1] == "failed" and k.starts is None, f"{os.path.basename(name)} uploaded as {radio}", k.said)


# ---------------------------------------------------------------- the tree

def t_lists(r):
    built = re.search(r"^set\(_vfo_radios (.*)\)$", read("CMakeLists.txt"), re.M)[1].split()
    check(sorted(built) == sorted(r.names), "the build's radios are the release's", sorted(set(built) ^ set(r.names)))
    app = re.search(r"\} FIRMWARES\[\] = \{\n(.*?)\n\};", read("main", "app_main.c"), re.S)[1]
    known = re.findall(r'\{ "(\w+)", +"([^"]+)", *(true|false) +?\}', app)
    check(len(known) == app.count('{ "') and all(r.names.get(k) == n and (b == "true") == (k in r.beta)
          for k, n, b in known), "the setup firmware's own, as the release names them", known)
    page = re.findall(r"\{id:'(\w+)'", re.search(r"^const RADIOS=\[(.*?)\];$",
                      read("components", "webcfg", "www", "index.html"), re.M | re.S)[1])
    check(len(page) > 15 and set(page) <= set(r.names), "the page's", sorted(set(page) - set(r.names)))
    for gone in sorted({*GONE, *r.retired}):
        left = [p for p in (f"sdkconfig.{gone}", f"dependencies.{gone}.lock", f"components/{gone}_client",
                            f"docs/{gone}.md", f"docs/{gone}") if os.path.exists(os.path.join(ARGS.root, p))]
        check(not left and f'"{gone}"' not in read("tools", "mkdocs.py"), f"nothing made for {gone}", left)
    rows = [(n, " ".join(rest.split())) for n, rest in
            re.findall(r'\{ \.name = "(\w+)"(.*?) \},', read("components", "kvstore", "kv_ns.c"), re.S)]
    keys = ", ".join(f'"key{i}"' for i in range(8))
    check(rows[8:11] == [("tchaser", f', .group = L("nodes", {keys})'), ("taghist", ", .flags = KVF_CACHE"),
                         ("tagtts", ', .group = L("on", "style", "voice", "key")')],
          "their settings' names, as they were", rows[8:])


def main():
    global ARGS
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--radio", required=True)
    ap.add_argument("--setup", required=True)
    ap.add_argument("--only")
    ARGS = ap.parse_args()
    only = ARGS.only.split(",") if ARGS.only else None
    with tempfile.TemporaryDirectory(prefix="retired-") as tmp:
        r = Repo(tmp)
        r.then = r.tree(r.head(), "then")
        for name in ("lists", "refused", "putback", "release", "next", "runs", "leaves", "dial", "fallback", "oldcard",
                     "wrong"):
            n = len(FAILS)
            # The knobs find what the setup firmware's release left there.
            if only is None or name in only or name == "release":
                globals()["t_" + name](r)
                print(f"-- {name}: {'ok' if len(FAILS) == n else 'FAILED'}", flush=True)
            if name == "release":
                r.now = r.tree(r.head(), "now")
                with open(os.path.join(r.now, "firmware", "index.json")) as f:
                    r.index = json.load(f)
    print(f"{len(FAILS)} failed")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
