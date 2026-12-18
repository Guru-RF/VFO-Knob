# A Bluetooth headset or speaker

The knob has a second chip beside its ESP32-S3: an ESP32 with classic
Bluetooth, which the S3 has not. With the companion firmware on it, the knob
is a Bluetooth headset's audio gateway — what a phone is to it — or a
Bluetooth speaker's music source. While a headset is connected:

- the knob's audio plays in it, as well as on the jack — mono, as the
  hands-free profile carries it: 16 kHz with a wideband headset, 8 kHz with
  an older one;
- its microphone is the one you transmit with, and the knob's own is off;
- its call button is a PTT: a press transmits, the next one stops. The slab
  keys as it always does, too;
- its logo shows at the right end of the PTT slab, which keeps its caption;
  the logo turns red while the headset has its microphone muted, and then
  neither the button nor the slab keys;
- its battery shows beside the logo, green, yellow or red, if the headset
  reports it ([Its battery](#its-battery)).

While a speaker is connected:

- the knob's audio plays in it as well as on the jack, a fifth of a second or
  so behind — the same in both of its channels;
- its volume is the knob's **VOLUME**, if it takes its volume from what plays
  to it, as most do: it turns itself to the knob's, and its own volume buttons
  or knob turn the knob's. One that does not keeps its own, and the knob
  turns down what it sends;
- it is sent its audio 12 dB down, a quarter, until its own **Level** is set
  on the configuration page ([Its level](#its-level));
- you transmit with the knob's own microphone, as with nothing connected,
  and the speaker falls silent while you do;
- its buttons key nothing;
- a speaker shows at the right end of the slab, where a headset's logo is —
  never red — and its battery beside it, if it reports it. See
  [A Bluetooth speaker](#a-bluetooth-speaker).

The receivers' firmwares, UberSDR, Kiwi888, OpenWebRX and WebSDR, only
receive: there the headset is for listening, and its logo shows beside the
spots or the receiver's name, never in red, since nothing keys. So it is with
the IC-R8600 receiver on the Icom firmware: the slab says **RECEIVER**, with
the logo at its end, and nothing keys.

The Telephone firmware opens the headset's audio for its calls only, as a
mobile phone does. The audio opens when a call rings in, so the ring plays in
the headset as well as on the jack, or when you dial. It closes when the call
is over. While a headset is connected, the call itself is only in the headset:
the jack stays silent. The headset's button answers a call that rings, and
hangs up one that is up; the knob's slab then declines a call ringing in.

The Clock firmware opens the headset's or the speaker's audio for its alarms
only: an alarm rings in it while it is connected, and not on the jack — the
jack plays the first second or so, while the audio opens — and the audio
closes as the alarm stops. A speaker's volume is the alarms' own, set on the
page: see [the Clock guide](clock.md#when-one-rings). Nothing there keys, and
no logo shows on the clock's faces.

The knob keeps two mic gains: one for its own microphone, one for a headset's.
A headset's microphone comes levelled, while the knob's own is quiet, so one
setting never suited both. The face's mic readout, and its editor, are for the
microphone in use; the editor's title says **HEADSET MIC** while a headset is
connected. A headset coming or going swaps them; a speaker leaves the knob's
own. The configuration page has both, under **Audio**. A call ringing in is
the knob's to ring, with its buzz and its face. There the headset's button
answers a call ringing in and hangs up one that is up, its mute only mutes,
and the slab stays the call's, with the headset's logo at its end: see
[the Telephone guide](phone.md#a-bluetooth-headset).

The pictures are the knob's own screens, drawn from the firmware's texts and
layout (`tools/mkdocs.py`).

## The second chip

The second chip comes with the companion firmware on it, and the knob keeps
it up to date by itself: it finds a newer release with its own update check,
or on its SD card, and hands it to the chip. It is the one update the knob
installs without asking: it never transmits, and the chip checks it and
falls back by itself.

The update goes only while the knob is idle and no headset or speaker is
connected — after two quiet minutes, never during an over or a call — and
takes about half a minute. The chip does not call the headset or speaker
meanwhile, but one switched on connects at once all the same, and the update
waits for the next quiet moment. The chip checks the firmware's signature,
keeps the one before until the new one has started and talked to the knob, and
goes back to it by itself if the new one does not settle. One that crashed,
hung or would not start is not sent again; one that went back for a power cut,
or for a knob that never answered it, may go again, three times at most.

The knob fetches the firmware while it starts, before the radio connects, or
later, after two quiet minutes; an over or a call stops that download too,
and it goes again at the next quiet moment. On the USB cable, where the knob
has no way out, the configuration page fetches it and hands it over when it
is opened, as it does the knob's own updates. **Check automatically every …
hours** at 0 stops the knob looking for it on the network too; a copy on the
SD card still goes.

The configuration page shows the second chip's version under **Bluetooth
headset or speaker** — a release, or a development build, which the knob
leaves alone — and an update's progress. A second chip whose firmware came
before speakers knows headsets only, and the page says so until its update.

### For developers

The companion firmware is `companion/` in the repository (ESP-IDF 5.5, target
`esp32`). The second chip's serial port is the knob's own USB-C, **plugged
in the other way round**: one way the cable reaches the ESP32-S3, the other
way the second chip's serial port (a CH340).

Once per knob, a cable writes what the knob's updates never do: a bootloader
that can go back to the firmware before, the partition table, an empty
otadata, and a first firmware. `tools/install-setup.sh` does it for a new
knob, after the ESP32-S3; on a knob in use, keeping its devices' pairings:

```sh
tools/install-setup.sh --second-chip                                # the latest release
tools/install-setup.sh --second-chip --chip-build companion/build   # a build of this tree's
```

After that, a development build goes on without a cable — the knob sends it
at a quiet moment —

```sh
cd companion && idf.py -B build build
curl -u admin:<password> -H "Expect:" --data-binary @build/vfo-knob-companion.bin \
     'http://<knob>/api/bt/update?force=1'
```

or by cable, only the firmware and an empty otadata, so that it is the one
that starts:

```sh
idf.py -B build -p /dev/ttyUSB0 app-flash
esptool.py -p /dev/ttyUSB0 erase_region 0xe000 0x2000
```

Never `idf.py flash`: that writes the bootloader and the partition table
again, which only the bench writes. Every build is signed with the knob's
key (`ota_signing_key.pem`): the chip takes an update only signed like the
firmware it runs. The knob's automatic updates leave a development build
alone. A test release is built the way `tools/release.sh` builds a release,
with an overlay — `-D COMPANION_DEFAULTS=<file>`, the file holding
`CONFIG_VFO_COMPANION_RELEASE=y`, `CONFIG_APP_PROJECT_VER_FROM_CONFIG=y` and
a version below any release, `CONFIG_APP_PROJECT_VER="v0.9.1"` say. A
release is published only after a knob has kept it and then taken an update
from it (`RADIO=companion tools/release.sh`).

Waveshare's own firmware, saved before the first of these with `esptool.py
-p /dev/ttyUSB0 read_flash 0 0x400000 waveshare-esp32.bin`, goes back with
`esptool.py -p /dev/ttyUSB0 write_flash 0 waveshare-esp32.bin`.

## Pairing

Open the knob's configuration page: hold a finger on the S-meter until the
knob clicks, then browse to the address on the card. **Bluetooth headset or
speaker** is there once the second chip runs the companion firmware.

1. Put the headset in pairing mode — on most, hold the call button with the
   headset off until its light flashes. A speaker has its own way, often a
   Bluetooth button held down.
2. **Find headsets and speakers**: the knob looks for ten seconds, headsets
   (🎧) and speakers (🔊) first in the list.
3. **Connect** beside yours.

The knob remembers it, and calls it whenever it is switched on, as a phone
does: switch the headset on and it is there in a few seconds. **Disconnect**
lets it go until it calls again or you connect it; **Forget it** unpairs it,
and forgets what the knob made of it, and its level.

### More than one

The knob calls one device, the last connected, but it keeps the pairing of
the ones before. The configuration page lists the last eight it has
connected, newest first, on every firmware, with **Connect** and **Forget**
beside each. To go from a speaker to a headset and back:

1. Switch on the one you want. No pairing mode.
2. **Connect** beside it.

The one in use is let go and stays paired, and the knob calls the new one from
then on. If the new one does not answer, the knob goes back to the one before,
a little later. Each keeps its own **Level** and **Use as**. A device still
connected to a phone or a computer may not answer: let it go there first.

**Forget** unpairs a device, as **Forget it** does the one in use, and takes
it off the list. A ninth device takes the oldest's place on the list; that
one stays paired, and **Find headsets and speakers** lists it again in its
pairing mode. One that has lost the pairing at its own end, reset to its
factory settings say, no longer connects from the list: **Forget** it, then
pair it again.

The list starts from the device the knob has when it gets this firmware. One
paired before that and left since needs its pairing mode once more.

## Its level

**Level**, beside the device on the configuration page, is how loud the
knob sends a headset or speaker its audio, on top of the knob's **VOLUME**:
from 24 dB less to 12 dB more, in steps of 3 dB, with **−** and **+**. Each
step is heard at once from the device connected, and the knob keeps it for
that device, by its Bluetooth address, on every firmware: each headset or
speaker has its own back when it connects.

Until one is set, a speaker is sent 12 dB less — a quarter — and a headset
0 dB, the jack's loudness at the **VOLUME** alone; the page says *a speaker's default* or *a headset's
default* beside the level while it is at that. A speaker is a loudspeaker,
and what suits earphones at a low **VOLUME** fills a room from one; but
speakers are not all as loud. 12 dB down suits a JLab Pop Party, and a small
one, a Sony SRS-XB100, plays far quieter there: raise its **Level**, and the
JLab stays as it is.

On a speaker whose own volume is the knob's **VOLUME** the level is on top of
the full level it is sent; on one that keeps its own, and on a headset, on
top of the jack's loudness. At 0 dB and below nothing passes full scale, the
most the audio carries. Above it a loud passage can, and the knob turns it
down rather than clip it: it holds the audio back a moment — 10 ms, 15 on
SVXConnect and the Telephone — to hear what comes, turns the level down
smoothly just before a loud passage, so that its peaks reach full scale and
go no further, and brings it back up over a fraction of a second after.
Raised that far, a level brings the quiet passages up while the loud ones
stay at the most the audio carries, without a crackle or a click. The moment
held back counts in a speaker's delay on the page; a step across 0 dB
repeats or skips it, once.

The knob keeps the levels of the last eight devices set, and a ninth forgets
the oldest; **Forget it** forgets the device's. It saves a level a couple of
seconds after the last step — never during an over or a call, as a flash
write would hold the audio up, and on Kiwi888 at a quiet moment of the
receiver, or half a minute on.

## On the knob

On every firmware a connected headset shows only its logo at the right end
of the slab, and its battery beside it where it reports one
([below](#its-battery)); the slab keeps its caption — **PTT**, **TX**, **----** —
as without a headset (the Telephone's slab is the call's:
[its guide](phone.md#a-bluetooth-headset)). The logo is in the face's own
colour; red while the headset has its microphone muted (not on a receiver,
where nothing keys); and white on the air, when the slab is red. A speaker
shows a speaker there instead ([below](#a-bluetooth-speaker)).

| A headset connected | Its microphone muted |
|---|---|
| ![A headset connected: its logo at the slab's end](headset/01-connected.svg) | ![Its microphone muted: the logo in red](headset/02-muted.svg) |

The headset hears what the jack plays, the knob's volume applied, its
**Level** on top — 0 dB until one is set ([Its level](#its-level)) — and its
own volume buttons after that. Its mute is read from the microphone gain it
reports — 0 while muted, as the Jabras do; a headset that does not report it
never turns the logo red.

### Its battery

A headset or speaker that reports its battery has it shown left of its logo,
as soon as it has said its charge: green from half the charge up, yellow
under half, red at a fifth and below — and its bar full, three quarters,
half, a quarter or empty, to the nearest quarter. On the air, on the red
slab, it is white, as the logo is. On every firmware, receivers included, and
for a speaker as for a headset. The configuration page says the charge after
the device's name: *battery 80 %*. The knob's own battery, while it runs on
it, looks the same but sits at the top of the arc, over the S-meter.

| Charged | Under half | Low |
|---|---|---|
| ![The headset's battery at 80 %: green](headset/07-battery-green.svg) | ![At 40 %: yellow](headset/08-battery-yellow.svg) | ![At 10 %: red](headset/09-battery-red.svg) |

Most headsets and speakers made to work with phones report it the way an
iPhone asks for it — when they connect, and again each time it changes by a
tenth: they say what they are with Apple's `AT+XAPL`, which the second chip
answers as an iPhone does, and their charge, in steps of 10 %, with
`AT+IPHONEACCEV`. The Jabra Evolve2 headsets ask so, and so do the JLab Pop
Party and the Sony SRS-XB100 speakers, over the hands-free link each opens
beside its music, which carries no call. A device that reports nothing
never shows a battery: the Marshall Stockwell III, for one. The hands-free
profile has a battery report of its own (1.7's HF indicators, `AT+BIEV`); the
Bluetooth stack on the second chip offers it to no headset, so a device that
reports its battery only that way shows none — one that sends it all the
same has it taken.

Nothing shows until the device has said its charge after it connected, and
the battery goes with the device — or with the hands-free link its charge
comes over: a speaker that closes that link and plays on shows no battery,
rather than a charge that no longer changes. A second chip whose firmware
came before this reports no battery; its update brings it.

## Transmitting

The headset's call button keys, and the next press unkeys; a tap on the slab
does the same, as without a headset. While the headset has its microphone
muted, neither keys — an over would be a dead carrier — and the knob clicks
three times and says **HEADSET MUTED**. Unkeying is never refused.
Locked, with the address card's **LOCK**, the button keys nothing either:
the knob clicks three times and its padlock goes red. On the air it still
unkeys.

![On the air through the headset](headset/04-on-the-air.svg)

If the headset goes out of reach, or its battery runs flat, while you
transmit, the knob unkeys: nobody could unkey from the headset any more.

## The boom arm as the PTT

On a headset that mutes its microphone when the boom goes up — the Jabras do
— the boom can be the PTT: tick **The boom arm is the PTT** under Bluetooth
headset or speaker on the configuration page. Lowering the boom transmits;
raising it stops.

![RAISE BOOM: the boom arm as the PTT, and down](headset/03-raise-boom.svg)

Never by itself: when the headset connects, or the knob starts, with the boom
down, the slab says **RAISE BOOM** in red, under its caption, and nothing
transmits until the boom has been up once. The call button works as above all
the while. The option is the knob's, whichever firmware it runs. Locked, with
the address card's **LOCK**, lowering the boom transmits nothing, and nor
does unlocking with it down; raising it still stops an over.

## An Abbree speaker-mic's PTT button

The Abbree speaker-mic, which calls itself **KST_…**, connects as a headset:
its speaker plays the knob's audio, and its microphone is the one you transmit
with. Its big PTT button is different. It doesn't send what a headset's call
button sends. It sends a music remote's two keys, and only over a link a
headset has no use for. So the knob leaves it alone unless you turn it on.

With the speaker-mic connected, tick **Its PTT button transmits — an Abbree
speaker-mic** under Bluetooth headset or speaker on the configuration page.
The knob then opens that link to this speaker-mic alone. Nothing plays over
it. From then on:

- held down, the button transmits; let go, it stops;
- it is refused as the call button is: not while the knob is locked (the
  padlock goes red), nor while the speaker-mic has its microphone muted; the
  knob clicks three times either way. If you are on the air already, a press
  keys nothing more, and its release stops the over;
- the knob stops transmitting if the speaker-mic goes out of reach, its
  battery runs flat or its audio closes. It also stops if the second chip
  hears nothing more of a press for three and a half seconds, and after three
  minutes on the air from one press. Press again to go on;
- the page shows the button, **held** or **up**, and how many presses it has
  had.

The option shows for a speaker-mic whose name starts with KST or contains
Abbree. It applies to that speaker-mic only, and the knob keeps it for that
one; no other headset is ever asked for its keys. It stays off until you tick
it, after an update too, and **Forget** turns it off along with the device.
If the second chip's firmware is too old, the page says so; its update brings
the option. The knob sends that update by itself to a second chip that can go
back to its firmware before ([The second chip](#the-second-chip)); one that
cannot needs a cable once first ([For developers](#for-developers)). The call
button, the slab and the boom arm work as before.

## A Bluetooth speaker

A Bluetooth speaker plays the knob's audio as the jack does — through A2DP,
the profile a phone plays music with — and is only an ear: you transmit with
the knob's own microphone, as with nothing connected, and the speaker's
buttons key nothing — its volume buttons turn the knob's **VOLUME**, if it
takes it (below). It gets the knob's one channel in both of its
own. A speaker shows at the right end of the slab, where a headset's logo is,
so that you see which microphone keys: in the face's own colour, white on the
air, and never red — there is no headset microphone to be muted. Its battery
shows beside it as a headset's does ([Its battery](#its-battery)). While you
transmit the speaker falls silent, as it sits beside the knob's microphone;
the moment of audio it had already taken in still plays out.

| A speaker connected | On the air with a speaker |
|---|---|
| ![A speaker connected: a speaker at the slab's end](headset/05-speaker.svg) | ![On the air with a speaker: the knob's own microphone, the speaker silent](headset/06-speaker-on-the-air.svg) |

The knob tells a speaker from a headset by itself. A scan reads each device's
class and the services it lists: one that plays music but takes no calls, or
that calls itself a loudspeaker, a portable or car audio set, or a hi-fi, is
a speaker; anything else is a headset — headphones that take calls too, since
their microphone is at your head. Some speakers call themselves headsets all
the same. Such a speaker hangs up every call's audio the knob opens on it,
and is found out by that the first time it connects, in about ten seconds of
it; the knob then calls it again as a speaker. A headset that has once kept
a call's audio open is never taken for a speaker that way, whatever drops
come later — a phone of its own taking it, say. It remembers what each device
is.

**Use as**, under the device's name on the configuration page, shows what the
knob made of it and why, and switches it: a headset used as a speaker, or a
speaker as a headset. The device connected is called again as the one
chosen, and the choice is kept; nothing automatic overrides it.

A speaker plays a fifth to a third of a second behind the jack: its own
buffer, a short one of the second chip's, and the stream's beat. The page
shows how far, beside its audio. With a speaker on the jack too, the room
hears both, the Bluetooth one a little later.

**Its volume.** Most speakers take their volume from what plays to them, as
from a phone: Bluetooth's remote control profile carries it (AVRCP's
absolute volume). The knob sets such a speaker to its **VOLUME** — the face's
readout and its editor, or the page's **Volume** — and sends it the audio at
full level with its **Level** on top, a quarter of full level until one is
set: the speaker's own amplifier turns it down from there. A speaker with no
volume buttons, then, is set from the knob, and one with buttons or a knob
of its own turns the knob's **VOLUME** with them: the face and the page
follow, and it is saved as a turn of the dial is. The dial turning goes to
the speaker a few times a second, its last position always. A **VOLUME** of
0 is silence on any speaker. The jack keeps the knob's **VOLUME**, as it
always has.

Until its **Level** is set, any speaker is sent a quarter of the level, 12 dB
less: a quarter of full level where its own volume is the knob's **VOLUME**,
a quarter of the jack's where it keeps its own. It is a loudspeaker, and what
suits earphones at a low **VOLUME** fills a room from one. The headset is sent
the jack's loudness at the **VOLUME** alone. Each one's **Level** raises or lowers that, for that device
alone: [Its level](#its-level). The jack's own level, for wired earphones
(**Audio** on the configuration page), changes neither.

When such a speaker connects, its audio waits until it has turned to the
knob's **VOLUME** — under a second for most, up to five for one slow to bring
up its remote control, or without one — so that it never plays at its own
level first; then its sound rises to the **VOLUME** over a second or so, a
little longer the higher its **Level**. Where it says it plays louder than
asked — a step of its own, or the dial just turned down — the knob turns down
what it sends by as much, at once. A turn of its own buttons right after a
turn of the dial is taken for the dial's own, and leaves the knob's
**VOLUME** as it is; when the two cross, the dial's wins.

A speaker that does not take its volume that way keeps its own, set by its
own controls, and the knob turns down what it sends to it as it does the
jack: the two together set how loud it plays — so set it with its own
controls, and fine-tune with the knob's. So does one that answers the knob's
first **VOLUME** louder than asked, or leaves three in a row unanswered: it is
not taken at its word, and the next **VOLUME** the dial turns to tries again.
The page says which a speaker is, under its audio: **Volume**, *the knob's
VOLUME*, *its own*, or *its own — it did not take the knob's VOLUME*. The
second chip sets no speaker's volume but at the knob's word, so with a knob
whose firmware came before this, a speaker keeps its own — where its own
controls left it, or the last knob firmware that set it: one without buttons
can then only be turned down further, from the knob.

- **The Telephone** plays a call on the jack and the speaker together, the
  speaker's audio open for calls only. The slab answers a call ringing in at
  once, the speaker under **ANSWER**; you talk into the knob's own microphone,
  muted at the start of each call, and the knob holds it back while the other
  end talks, as without a speaker — longer by the speaker's lag:
  [its guide](phone.md#a-bluetooth-headset).
- **The receivers** play in it — on the UberSDR firmware with the speaker
  beside the spot, on the Kiwi888 firmware beside the receiver's name, both
  ears together, on the IC-R8600 at the end of **RECEIVER** — and nothing
  keys.

A second chip whose firmware came before speakers knows headsets only; a
knob whose firmware came before them is never given a speaker — to it every
device is a headset, as before. A second chip whose firmware came before
speakers' volume leaves every speaker's own volume to it, and the knob turns
down what it sends; its update brings the rest.

## From a computer

```
GET  /api/bt                        the headset or speaker, its state, the devices
                                    connected before, what a scan found; the second
                                    chip's firmware, and its update
POST /api/bt   do=scan              look for headsets and speakers, ten seconds
               do=connect&bda=…     pair if need be, and connect
               do=disconnect
               do=forget&bda=…
               do=kind&bda=…&kind=speaker
                                    use it as a speaker (kind=headset: as a headset)
               do=level&bda=…&level=-6
                                    its level, dB: -24 to 12, in steps of 3
               do=boom&on=1         the boom arm as the PTT (on=0: not)
               do=pttkeys&bda=…&on=1
                                    an Abbree speaker-mic's PTT button transmits,
                                    for that device only (on=0: off)
POST /api/bt/update                 a signed second-chip firmware, as the body:
                                    the knob sends it at a quiet moment
               ?force=1             a development build, or an older one, too
```

`/api/bt/update` needs a second chip that can go back to its firmware before,
which a cable sets up once ([For developers](#for-developers)). The knob
sends the firmware only after two minutes with no headset or speaker
connected, no over and no call, and it stops at once for any of them. The
chip checks the firmware's signature, and goes back to the one before by
itself if the new one does not settle. Without `force`, the knob sends only
to a chip that runs a release, and only a firmware with a release's version
(`v1.18.0`, not a development build's `v1.18.0-2-g…`) newer than the chip's;
never one that crashed, hung or would not start on it, nor one the chip
restarted into three times without keeping it. The page shows the update's
progress under **Second chip**.
`GET /api/bt` says, under `upd`, what the knob holds or sends, the last
result, the release it knows of (`offer`), and the firmwares it will not send
again (`blocked`). It says what the device is, `kind` — `headset` or
`speaker` — and how the knob came to it, `kind_why`: `class` (its class and
services), `drops` (it hung up a call's audio at once), `no a2dp` (and then
had no A2DP to play to), `user` (**Use as**). Then `svc`, the services its scan
answer listed (`a2dp,hfp,hsp,avrcp`), and `delay`, how many ms behind the
jack a speaker plays; each device a scan found has its `kind` and `svc` too.
`volume` says what a speaker connected does with the knob's **VOLUME**:
`knob` (its own volume is the knob's), `asking` (it takes it, on its way),
`own` (it keeps its own, and the knob turns down what it sends), `refused`
(it takes its volume from what plays to it, but answered the knob's louder
than asked, or not at all: it keeps its own, the knob turns down what it
sends, and the next **VOLUME** tries again), or `""` with no speaker;
`av_volume` whether the second chip sets a speaker's volume at all.
`battery` is the device's charge as it last reported it, 0 to 100 (%), or -1
while it is not known — none connected, nothing said yet since it connected,
or a second chip whose firmware came before batteries.
`level` is the device's level, in dB — its own, set with `do=level`, or its
kind's — and `level_default` its kind's: -12 for a speaker, 0 for a headset;
both `null` with no device. `do=level` takes any device's address, connected
or not, and a level outside the steps is answered 400.
`speakers` says whether the second chip plays to speakers at all; `do=kind`
to one that does not is answered 409.
`ptt_keys` covers an Abbree speaker-mic's PTT button:

- `firmware`: this firmware's headset keys a radio;
- `chip`: the second chip's firmware takes the button;
- `on` and `bda`: whether the option is on, and the speaker-mic it is on for;
- `held`: a press is held now;
- `presses`: the presses since the knob started.

`do=pttkeys&on=1` is answered 409 when either firmware does not take the
button; `on=0` is always taken.
