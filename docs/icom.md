# The Icom firmware

`vfo-knob-icom` talks to an Icom radio itself, over the radio's own network
protocol — the one RS-BA1 and wfview use — with receive and transmit audio:
the knob and the radio are a complete station, with no computer in between.
It knows the **IC-705** (its memories, its preamp), the **IC-7300MK2** (HF,
6 m and 4 m, and its squelch), the **IC-7610** (MAIN
and SUB, its antennas and its tuner), the **IC-9700** (2 m, 70 cm and 23 cm,
each band's power in its own watts) and the **IC-R8600** receiver (10 kHz to
3 GHz and its three antennas — and nothing to key). Its face wears Icom's
colours. An IC-705 can also be reached over Bluetooth:
[Over Bluetooth](#over-bluetooth-ic-705).

With an IC-7300MK2, set the radio's modulation input to LAN yourself before
you transmit. What has been tried on one, and what has not, is under
[The IC-7300MK2](#the-ic-7300mk2).

Two further models have partial support based on wfview's descriptions: the
**IC-7760** (MAIN and SUB, 200 W) and the **IC-905** (2 m to 6 cm, and
3 cm with its CX-10G, each band's power in its own watts). The knob
does not switch their modulation input and
does not read their memories; see [Not yet tried](#not-yet-tried).

The pictures are the knob's own screens, drawn from the firmware's texts and
layout (`tools/mkdocs.py`); the orange marks are what your hand does.

On WiFi or LAN, the IC-705, IC-7300MK2, IC-7610, IC-7760, IC-9700, IC-905
and IC-R8600 can supply CI-V scope rows. Tap the S-meter to cycle through
Classic (stops scope output), Combined (keeps touch PTT where available) and Panorama
(no touch PTT). Hold the plot to crop the radio’s span with the dial, or
set a default and band overrides under **Spectrum & waterfall**. The scope
reports relative levels, so the colour scale is uncalibrated. Unlisted
models and Bluetooth keep the original dial.

## Before you start: the radio

The knob logs in to the radio as one of its network users, as RS-BA1, RS-R8600
and wfview do, and the radio must be on the same network as the knob. Out of
the box remote control is off on every one of them.

| Radio | On the radio | |
|---|---|---|
| **IC-705** | *MENU » SET » WLAN Set* | WLAN **ON**, **Connection Type: Station**, and your WiFi network |
| | *MENU » SET » WLAN Set » Remote Settings* | **Network Control: ON**, and a **Network User** with a name and a password |
| **IC-7610** | its **LAN** socket | a network cable to your router or switch |
| | *MENU » SET » Network* | **Network Control: ON**, and **Network User1** with a name and a password |
| **IC-9700** | its **LAN** socket | a network cable to your router or switch |
| | *MENU » SET » Network* | **Network Control: ON**, and **Network User1** with a name and a password |
| **IC-R8600** | its **LAN** socket | a network cable to your router or switch |
| | *MENU » SET » Network* | **Network Control: ON**, and **Network User1** with a name and a password |
| **IC-7300MK2, IC-7760, IC-905** | their **LAN** socket | a network cable to your router or switch |
| | the radio's network settings (as on the IC-7610; not yet checked here) | **Network Control: ON**, and a network user with a name and a password |

What most often stands in the way:

- **The user name is case-sensitive:** `ON6URE` and `on6ure` are two users.
- **A fixed address.** Give the radio the same IP address every time — a
  reservation in your router, or a fixed address in the radio's network
  settings — and enter that on the knob, not a name: a radio on WiFi that
  dozes answers its name only some of the time.
- **The ports.** The knob asks for the radio on its control port, `50001`;
  the radio then names its serial (CI-V) and audio ports, `50002` and `50003`.
  All three are UDP, on the radio's own network: leave them as they are, or
  change the knob's **Port** with the radio's.
- **One remote client at a time.** With RS-BA1, RS-R8600 or wfview connected,
  the radio has no room for the knob: close the other one first.
- **Standby, to be switched on from the knob** (on a network cable: IC-7610,
  IC-9700, IC-R8600). Set **Power OFF Setting (for Remote Control)** to
  **Standby/Shutdown** (*SET » Network*), and switch the radio off with
  **Standby (for Remote Control)**: see [Standby](#standby-switching-the-radio-on-and-off).
- **After a restart.** When the knob went away without saying goodbye — the
  power pulled — the radio keeps that session for a while. The knob waits for
  it to let go, and shows **NO LINK** until then: a minute or so.

## Tell the knob where the radio is

Open the knob's configuration page — hold a finger on the S-meter until the
knob clicks, and browse to the address on the card; user `admin`, password
`admin`; the page first asks for a password of the knob's own, 8 to 32
characters, and shows nothing else until it has one. Then, under **Icom
radios**:

| Field | |
|---|---|
| **Name, on the knob** | what the dial calls it, `IC-705` |
| **Host** | the radio's IP address, or `IC-705.local`. An address is steadier: a radio that dozes on WiFi answers its name only some of the time |
| **Port** | `50001` |
| **User name**, **Password** | the radio's network user |

Up to four radios can be listed; **In use** is the one the knob starts with.
Until the radio answers, the knob says so, with its own addresses:

![NO LINK, with the knob's addresses](icom/02-no-link.svg)

## The face

![The Icom face, its parts named](icom/01-face.svg)

| Part | Tap | |
|---|---|---|
| **S-meter** | hold: the address card, **LOCK** and, where the radio can be woken again, **STANDBY** | S-units, peak held a second; dBm under the reading |
| **Battery** | — | the knob's own, over the reading, while it runs on it: full to empty by the quarter, green from half its charge up, yellow under that, red at a fifth and below. None on USB power, nor on the air |
| **AGC** | the AGC editor | FAST, MID, SLOW |
| **P.AMP** | the preamp editor | OFF, 1, 2 — or ON where the band has only one |
| **Band** | the band editor | the band's own frequency, on a tap on the panel — only the bands the radio has: on the IC-9700 2 m, 70 cm and 23 cm; on the IC-7300MK2 HF to 4 m; on the IC-905 2 m to 3 cm |
| **Mode** | the mode editor | USB, LSB, CW, CW-R, AM, FM, RTTY, DIGU, DIGL — on the IC-R8600 WFM in place of DIGU and DIGL |
| **Filter** | the filter editor | the radio's FIL1, FIL2, FIL3 |
| **Frequency** | a digit: the tuning step | the underlined digit is the step; from 1 MHz up the digits under it stay as they are; from 1 GHz up the digits read MMMM.kkk.h, and from 10 GHz (the IC-905's 3 cm) the first of them reads 10: 10368.200.0; in FM and AM from 27 MHz, the channel step [when one is chosen](#channel-steps-in-fm-and-am) |
| **Step, RIT** | RIT: its editor, 10 Hz a detent, the first onto the 10 Hz grid; in FM and AM from 27 MHz, the step: [its channel step](#channel-steps-in-fm-and-am) | RIT in amber when set; none on the IC-R8600 |
| **Volume, mic gain** | their editors | the knob's own levels; the IC-R8600 has only the volume |
| **PTT** | key, and key off; on the IC-7610, hold: the antenna | see [Transmitting](#transmitting) and [the antennas](#main-sub-and-the-antennas-ic-7610); on the IC-705 and the IC-9700 a held press keys as it lifts; on the IC-R8600 **RECEIVER**, nothing to key — hold: the antenna |

Unplugged, the knob runs on its own battery and shows its charge at the top
of the arc, as a phone does — on every firmware's face. On USB power the
charge cannot be read: a knob that has run on its battery shows a green bolt
there instead, as the cable charges it, and one that never has shows
nothing. The address card says which: **battery 85 %**, or **on USB power**.

![On its own battery: the knob's charge at the top of the arc](icom/24-battery.svg)

## Tuning

Turn the knob to tune: a slow turn moves a step at a time, a flick crosses a
band. Tap a digit to tune by that decade. From the 1 MHz digit up, the
digits under it stay as they are: at the 10 MHz digit, 145.500 goes to 155.500.

![Turn to tune, tap a digit for its step](icom/03-tune.svg)

### Channel steps in FM and AM

With the radio on WiFi or the LAN (not [over
Bluetooth](#over-bluetooth-ic-705)), in FM and AM from 27 MHz up (CB, 10 m,
6 m, 4 m, 2 m, 70 cm and the bands above), the knob can tune by a channel's
step instead: 5, 6.25, 12.5, 25 or 50 kHz. DV and WFM keep the digits' steps.
Tap the step's name, at the left under the frequency, and turn to choose; a
tap on the panel sets it. **OFF** is the digits' steps, as in SSB, and it is
off until you choose one. The configuration page has the same choice, under
**FM and AM from 27 MHz: the step**, and the knob keeps it on its card when it
restarts.

![A tap on the step, in FM on 2 m: its channel steps](icom/34-channel-pick.svg)

With 12.5 kHz the knob lands on the channels (145.525, 145.537.50, 145.550),
and the step reads 12.5 kHz under the 10 kHz digit. In another mode, or below
27 MHz, the step goes back to the one you had before, and a tap on the step's
name does nothing there; back in FM or AM up there, the channel step comes
back.

![FM on 2 m: a channel's step, 12.5 kHz](icom/34-channel-step.svg)

A tap on a digit in FM or AM from 27 MHz tunes by that digit's step, the
digit under the channel step's name too (10 kHz under 12.5 kHz, 1 kHz under
6.25 kHz), and turns the channel step **OFF**. To have it again, tap the
step's name and choose it: the list opens on **OFF**. A tap on a digit in
another mode, or below 27 MHz, changes the step alone and keeps your channel
step for FM and AM.

![A tap on the 10 kHz digit: 10 kHz, the channel step OFF](icom/34-channel-digit.svg)

## Changing a setting

Tap a part of the face and its editor comes up; turn the knob to choose.

- **Band** and **mode** change on a tap *on the panel*; a tap anywhere else
  leaves them as they were.
- **Filter**, **AGC**, **preamp**, **RIT**, **volume** and **mic gain** apply as
  you turn; any tap closes them.

| Mode: tap the panel | Filter: applies as you turn |
|---|---|
| ![MODE: USB](icom/04-mode.svg) | ![FILTER: FIL1](icom/05-filter.svg) |

## Swipes

| Swipe | Opens |
|---|---|
| **From the left** | RF GAIN, then — a tap on it — POWER, in watts: the band's, on the IC-9700 (100 W on 2 m, 75 on 70 cm, 10 on 23 cm). Not on the IC-R8600. With a web SDR playing, BALANCE comes first |
| **From the right** | the IC-7610's TUNER: in the line, or out; the SQUELCH of the IC-705, the IC-7300MK2, the IC-9700 (the band the radio has selected) and the IC-R8600: 0 % is OPEN, and it applies as the knob turns |
| **Down** | RX — LOCAL or a web SDR — then, on the IC-7610, MAIN or SUB and the antenna; on the IC-R8600 the antenna; on the IC-705 and the IC-9700, V/M. The antenna is a press held on the slab away, too |
| **Up** | RADIO: another of the knob's radios |

### RF gain, power and the tuner

Both levels apply as the knob turns, and a tap anywhere closes them. The tuner
is only switched in or out: no tune cycle, nothing transmitted.

| RF GAIN | POWER | TUNER (IC-7610) |
|---|---|---|
| ![RF GAIN 80%](icom/06-rf-gain.svg) | ![POWER 50 W](icom/07-power.svg) | ![TUNER ON](icom/08-tuner.svg) |

### MAIN, SUB and the antennas (IC-7610)

Swipe down, and after **RX** the IC-7610 offers its receiver and then its
antenna: ANT1, ANT2, and each with its RX input. Each takes a tap on the panel.
On SUB the knob does not key the radio: SUB only listens.

The antenna is also a press away: hold **PTT** half a second, until the knob
buzzes, and its editor comes up in place of keying — turn, and tap the panel; a
tap anywhere else leaves it as it was. A press held that long never keys. A tap
on PTT is still PTT, keyed 0.15 s after the finger lifts: the glass now and
then loses a held finger for up to about 0.13 s, and that must never be taken
for a tap — so two taps closer together than that are one press. On the air a
touch unkeys at once and no hold opens anything; the knob switches no antenna
relay under power. On a radio with no antenna to choose — the IC-705, the
IC-9700 — a tap, or a held press, keys as the finger lifts, as ever.

| VFO | ANTENNA | Held on PTT |
|---|---|---|
| ![VFO: SUB](icom/09-vfo.svg) | ![ANTENNA: ANT1+RX](icom/10-antenna.svg) | ![ANTENNA: ANT2, held up from the slab](icom/23-hold-antenna.svg) |

### Memory mode (IC-705, IC-9700)

Swipe down to **V/M** and choose **MEMORY**: the frequency readout becomes the
channel — its name, number, frequency, shift and tone — and the knob steps
through the programmed channels of one group. Tap the group, where the band
was, to choose another. **VFO** brings the VFO back, simplex.

On the IC-9700 the group is the band the radio is on — its 2 m, 70 cm or
23 cm channels — and its name stands where the group's number would: to reach
another band's channels, change band in VFO mode first.

| V/M | A channel |
|---|---|
| ![V/M: MEMORY](icom/11-vm.svg) | ![ON0ORA, M40, 438.800 −7.6](icom/12-memory.svg) |

### Satellite mode (IC-9700)

In satellite mode the radio's own dial moves SUB, the uplink, with MAIN, the
downlink, while its tracking is on. A turn of the knob reaches MAIN alone until
you say how the uplink should follow: on the configuration page, under the
radio's login, **IC-9700 in satellite mode: the uplink, on a turn**. **Moves the
same way** is normal tracking, **Moves the other way** reverse tracking, the one
for most linear transponders; FM satellites use normal. No command tells the
knob how the radio's tracking is set, so set it the same on both. The radio's
satellite memories do not keep it either, so check both when you change
satellite. The knob looks for satellite mode itself: outside it, this does
nothing.

Keep MAIN selected on the radio. Tuned on the radio's own dial, the radio moves
both as it always does, and the knob follows.

### The IC-R8600, a receiver

The knob tunes the IC-R8600 from 10 kHz to 3 GHz, in its USB, LSB, CW, CW-R,
AM, FM, WFM and RTTY, with its AGC, its preamp and its filters. From 1 GHz up
the digits move over — 1296.200.0, a MHz digit more and the 10 Hz one gone —
and the finest step is 100 Hz. Swipe down, after **RX**, for its antenna:
ANT1, ANT2 or ANT3 — or hold **RECEIVER** half a second, until the knob buzzes.
Swipe from the right for its **SQUELCH**, which works in
every mode, SSB and AM too: 0 % is OPEN, and it applies as the knob turns.

The slab says **RECEIVER**: nothing on the knob keys it — not the glass, not a
headset's button or its boom arm — and a Bluetooth headset just listens. RIT,
the microphone, RF gain and power, and memory mode are the transceivers'.

| The receiver | From 1 GHz | ANTENNA | SQUELCH |
|---|---|---|---|
| ![RECEIVER on the slab, 145.500 FM](icom/19-receiver.svg) | ![1296.200.0 USB on 23 cm](icom/20-ghz.svg) | ![ANTENNA: ANT3](icom/21-r8600-antenna.svg) | ![SQUELCH 30%](icom/22-squelch.svg) |

### Another radio

With more than one radio in the list, swipe up: turn to one, tap the panel, and
the knob restarts into it — with or without a link to the one it leaves. Under
the name, **LAN** says how it is reached.

![RADIO: IC-705, LAN](icom/13-radio.svg)

## A web SDR beside the radio

A KiwiSDR, a Web-888 or an UberSDR can play beside the radio, following its
frequency, mode and passband — in CW the station on the dial is heard at the
receiver's own CW tone, as on its own page (below). Add them under **Web SDRs**
on the configuration page — each with a **Test** — then swipe down and choose
one.

With one playing, the radio is in the left ear and the SDR in the right, both
brought to the same loudness. The SDR's S-meter is the thin blue line outside
the radio's, its reading the blue one under the radio's; **BALANCE**, first on
the swipe from the left, fades from one to the other. The SDR is silent while
you transmit.

A web SDR hears what it covers — a KiwiSDR or an UberSDR up to 30 MHz, a
Web-888 to about 62 MHz. Where it cannot reach the radio's frequency — 6 m on
a KiwiSDR, the IC-9700's bands or the IC-R8600 above 62 MHz on any of them —
it goes quiet rather than play the top of its range: its thin line goes, and
*can't reach* takes its reading's place, in amber. It stays logged in
meanwhile, nothing sent to it at every turn of the dial, and plays again the
moment the radio is back within its range — unless its owner's limit on idle
listening has ended the session meanwhile (*time up*: choose it again); the
radio page and the configuration page say what it covers (*out of range: it
covers 0-30 MHz*). It keeps one of the receiver's channels all the while:
staying up there, choose LOCAL.

![The IC-9700 on 2 m: the web SDR cannot reach it, can't reach in amber where its reading was](icom/25-sdr-out.svg)

An UberSDR plays here through its Kiwi input: its own address on your
network with port **8073**, its KiwiSDR compatibility switched on
(`enable_kiwisdr` in its configuration). Its `https://` tunnel carries its
own page only, not this. Its bypass password, where you need one, goes in
**Password** — on its own network you need none — and the time-limit
password is a KiwiSDR's only. In CW the knob centres the SDR where the
receiver does: a KiwiSDR on its 500 Hz tone, or wherever its owner set it, an
UberSDR on the carrier, with its own tone.

A KiwiSDR behind the kiwisdr.com proxy or Cloudflare is reached only over
https: give it by its `https://` link, pasted whole
(`https://n0bqv.proxy.kiwisdr.com`, `https://kiwisdr.on3rvh.be`), and the
knob speaks to it over TLS, its certificate checked against the authorities
a browser trusts, for its name (not its dates). The first connection to one
takes a few seconds longer, the knob doing TLS in software; the next ones to
the same receiver are quick where its front lets the knob resume. An
`http://` link it answers with a redirect to https on its own host is
followed at once, and kept: the page shows the `https://` link from then on.
A redirect anywhere else is not followed (*moved*; the page's **Test** says
where to), and a receiver whose certificate does not check out is not spoken
to (*certificate*): both wait until it is chosen again or the list is saved.

| RX | Playing | BALANCE |
|---|---|---|
| ![RX: Web-888](icom/14-rx.svg) | ![The SDR's S-meter in blue](icom/15-sdr.svg) | ![BALANCE: L \| R](icom/16-balance.svg) |

On the dial each receiver goes by the name you gave it on the page; without
one, by the antenna its status page names, once the knob has read that, else
by its address, with the port where another receiver shares it, so four
receivers on one address stay apart. **Test** puts the name an unnamed one
gives itself in its **Name** box, and **Save** keeps it. **Your name, for
their owners**, under the list, is what each receiver's owner sees the knob
as among those listening: your callsign, say; left empty, *VFO-Knob*.

Its owner's limits are kept. A receiver that turns the knob away because
its listening time for the day is used up says *day limit*, and the knob
leaves it alone, through restarts, until the receiver shows it has restarted
or, on a KiwiSDR, a day has passed. Choosing it again (swipe down, tap) is one
more try, and the knob takes two such refusals at most: a Kiwi bars an
address for good after five. One that ended a session nobody used says
*time up*, one whose owner sent the knob away *kicked*; both wait to be
chosen again, even after a crash, as does one that refuses this address.
A receiver with time limits that leaves the knob's login unanswered counts
as such a refusal, in case its answer was one; and with its settings memory
full (*memory full*) the knob logs in to one with time limits only when you
choose it. The knob logs in as the receivers' own apps do, so an owner's
limits on apps hold for it: a KiwiSDR whose status page lets no apps in says
*no apps* at once, and one whose channels for apps are all taken says
*busy*, *no apps* after the third time. A wrong password (*password?*) and an
address where no Kiwi answers (*not a kiwi*) wait until it is chosen again
or the list is saved; on its own the knob tries one receiver at most six
times in ten minutes. **Test** never logs in to a receiver at its day limit,
nor beside the knob's own login to one: the two never log in at once.

## Transmitting

**PTT** is a toggle: tap to key, tap again to unkey. It keys as the finger
lifts from a tap — on the IC-7610 0.15 s after, where a press held half a
second opens the antenna instead — and a swipe that starts on it never keys;
on the air a touch unkeys at once. The face turns red: SWR across the left
half, forward power in watts across the right, the microphone on the thin
inner ring.

To transmit only while a finger stays on it, tick **Hold the PTT to transmit**
under **Audio** on the configuration page; unticked, as the knob comes, PTT is
the toggle above. Ticked, a press that has stayed a tenth of a second in place
keys — a tap, or a swipe that starts on the slab, keys nothing — and the radio
unkeys 0.15 s after the finger lifts: the glass now and then loses a held
finger for a moment, and a finger back in place sooner is the same over. A
swipe, the link going, or the face taking the press from the finger — a
question coming up under it — unkeys at once. On the air some other way (a
headset's button), a press unkeys at once, as ever. The lock, a muted headset
microphone and a refused key hold as for a tap. A held press then keys, and
opens no antennas: swipe down for them.

The knob's audio reaches the radio over the network: for each over the knob
switches the radio's modulation input to it — WLAN on the IC-705, LAN on the
IC-7610 and the IC-9700. Once the radio is back on receive, the knob puts the
input back to what it was, and asks until the radio reads it back that way.
Nothing to set on the radio for that, on those three. A knob switched off or
cut from the radio in the middle of an over remembers what to put back. At its
next connection to that radio it puts the input back, if it is still on the
network; an input you have changed since is left as you set it. On the
IC-7300MK2, the IC-7760 and the IC-905 the knob does not switch it yet: set
**DATA OFF MOD** (and **DATA MOD**, for the data modes) to **LAN** on the
radio, or the over goes out on the radio's own microphone.

![On the air: SWR 1.3, 50 W of 100](icom/17-tx.svg)

### With the radio's own microphone

Until set, the knob transmits its own microphone, or a Bluetooth headset's.
To transmit with the radio's own microphone instead, set **Transmit with** to
**The radio's own microphone** under **Audio** on the configuration page.
The over then goes out on whatever the radio's modulation input is set to:
its MIC, a computer on USB, ACC. The knob's PTT only keys the radio, as a foot
switch would, and never touches its modulation input. The knob's microphone
stays off, and so does the mic ring on the face. It applies from the next time
you key.

Nothing vibrates on the air — the motor sits beside the microphone and would be
heard — and the radio's own transmit time-out is the backstop: set it.

### If the link goes during an over

The knob gives the over up as soon as the radio ends the session, or once it
has heard nothing from the radio for five seconds. It switches its microphone
off, says the unkey again in case the radio still hears it, logs out and
restarts.

It never keys by itself, and a press made without a link is refused, not kept
for later. What it does keep, through the restart, is which radio it had
keyed. If that radio is still transmitting on the knob's key when the two meet
again, the knob unkeys it first. This holds for every radio in the knob's
list, four at most: another one you turn to meanwhile is left alone, and keys
as ever.

**OTHERS KEYED**, and no key: four other radios are still waiting for their
unkey, after changes to the list. Any of them may still be on the air. Make
sure, at each of those radios, that its transmitter is off, and then go back to
it with the knob: its record clears once the radio reports that it is
receiving. Pulling the knob's power is no way out: the knob then forgets those
radios, on the air or not.

**What the knob cannot do** is reach a radio over a network that is gone, or
remember an over with its own power pulled. The radio then stays on the air
until it notices that the knob is away — how soon differs, and has not been
measured on every model — or until its own transmit time-out. Even with the
network back it can hold the old session for a minute or so, and only then can
the knob unkey it. Icom's menus call the time-out the *Time-Out Timer*, and it
may be off as the radio comes: set it before you transmit from the knob.

## Standby: switching the radio on and off

As RS-BA1 does, the knob can switch on a radio that is in standby, and put it
back there: a radio on a network cable — the IC-7610, the IC-9700 and the
IC-R8600. The IC-705 on WiFi does not keep its network up in standby, so the
knob cannot reach it there, and offers it no **STANDBY**. This is the network
firmware's; `vfo-knob-icombt` does neither.

**On the radio.** Set **Power OFF Setting (for Remote Control)** to
**Standby/Shutdown** (*SET » Network*) and switch the radio off by holding
POWER and choosing **Standby (for Remote Control)**. The radio keeps its
network up, its power LED blinking orange. Switched off with
**Shutdown**, or with the setting at **Shutdown only**, it leaves the network,
and only its own POWER key brings it back.

**Switching it on.** In standby the radio lets the knob log in, but answers
nothing. When the knob starts and finds it like that, it sends Icom's
power-on command (CI-V `18 01`) and shows **WAKING RADIO** until the radio
answers, up to half a minute. Then the dial comes back as ever. The knob does
this by itself only once after it starts. If the radio goes to standby later
while the knob is running (you switched it off at the radio), the knob leaves
it alone and asks: **POWER ON**. Tap the panel to switch it on.

**Putting it in standby.** Hold the S-meter for the address card: beside
**LOCK** is **STANDBY**. Tap it, turn to **STANDBY** (the knob offers **KEEP
ON** first) and tap the panel. The knob sends `18 00`, logs out, and asks
**POWER ON** until you want the radio back. **STANDBY** is only on the card
while the radio is on and receiving, the knob unlocked, and the radio has said
that its Power OFF Setting is **Standby/Shutdown**. That way the knob never
switches off a radio it could not switch on again. The knob reads that setting
on the IC-7610, IC-9700 and IC-R8600. The IC-7300MK2, IC-7760 and IC-905 can
be woken, but get no **STANDBY**: their setting's number has not been checked
here.

| The card | The question | In standby | Waking |
|---|---|---|---|
| ![STANDBY beside LOCK on the address card](icom/30-standby.svg) | ![KEEP ON or STANDBY](icom/31-standby-ask.svg) | ![POWER ON](icom/32-power-on.svg) | ![WAKING RADIO](icom/33-waking.svg) |

A restart of the knob forgets that it put the radio in standby: it wakes it
as it starts. **Not yet tried on a radio**: the commands are Icom's own, from
the radios' CI-V reference guides, sent as wfview sends them over the network.
A log from your radio is very welcome.

## Over Bluetooth (IC-705)

`vfo-knob-icombt` is this firmware for an **IC-705 over Bluetooth** instead of
the network: the knob's second chip opens the radio's Bluetooth serial port
(SPP) and speaks CI-V on it, the same commands as over the LAN. No WiFi
network, no network user and no password are needed — WiFi is only for the
knob's page and its updates. It is a **beta**.

| Works | Not over Bluetooth |
|---|---|
| Tuning, the step, the mode and the filter | Audio: you hear the radio on its own speaker or phones, or a headset paired with the radio |
| The S-meter, AGC, preamp, RF gain, RIT | The knob's microphone: an over is the radio's own microphone's |
| Memory mode, V/M, the band | A headset or speaker on the knob: the second chip is the radio's |
| The PTT, as on the network — not yet tried on the air | The spectrum and waterfall, and a web SDR beside it |
| **VOLUME** is the radio's AF gain, **MIC GAIN** its MIC gain — not yet tried on a radio | FM and AM's [channel steps](#channel-steps-in-fm-and-am): the digits' steps alone |
| What the radio reports when you turn its own dial or its AF gain | |

**The PTT** keys the radio as over the network, and the radio transmits from
its own microphone — or from a Bluetooth headset you paired with the radio
itself (*Pairing/Connect » Device Search » Search Headset*). Nothing goes on
the air from the knob's microphone. Set the radio's own time-out timer
(*SET » Function » Time-Out Timer*). Should the link drop, or the radio fall
silent, during an over, the knob unkeys at once: it says the unkey again and
closes the link. Until the radio has said it is receiving, the knob goes on
owing it the unkey — through a restart too — and says it first on the next
link. With no link to say it on, the knob restarts, as it does when an unkey
goes unanswered on the network. A radio out of reach cannot hear it, and whether the IC-705 ends an over
by itself when the link goes has not yet been tried.

**VOLUME and MIC GAIN.** Turned on the knob, they set the radio's AF gain and
MIC gain: VOLUME's 0–100 is the AF gain's 0–100 %, and MIC GAIN's 100 (the
knob's middle) is the radio's 50 %, its default. When the link opens, the knob
takes the radio's levels, never the other way round, and follows the radio
when you turn its AF gain there.

**On the radio**, once:

| Where | Set |
|---|---|
| *MENU » SET » Bluetooth Set* | **Bluetooth: ON** |
| *MENU » SET » Bluetooth Set » Data Device Set* | **Serialport Function: CI-V (Echo Back OFF)** — the default |
| *MENU » SET » Connectors » CI-V* | **CI-V Address: A4**, the default, and **CI-V Transceive: ON** |

**Pairing.** With no radio chosen, the knob shows **FIND RADIO** and looks for
one. On the radio touch *SET » Bluetooth Set » <<Pairing Reception>>*: while
it waits, the knob finds it — it is named `ICOM BT(IC-705)` — and asks to pair.
The radio shows a passkey: touch **CONFIRM**. The knob keeps that radio from
then on, and its page shows it under **IC-705 over Bluetooth**, with **Find
radios** to choose another and **Forget this radio** to start again. Both
restart the knob.

![No radio chosen yet: Pairing Reception on the IC-705](icom/28-bt-find.svg)

**Reconnecting.** Out of range, the radio switched off, or the link dropped:
the face shows **NO LINK**, and the knob tries again by itself — after a
second, then waiting longer each time, up to half a minute. The page's
**Last** line says why the last try failed:

| It says | What to do |
|---|---|
| refused: not paired? open Pairing Reception | The radio forgot the knob, or was never paired: pair again as above |
| the radio did not answer: off, or out of range | Switch it on, or come closer: Bluetooth reaches about 10 m |
| no serial port on the radio: its Bluetooth off? | *Bluetooth Set » Bluetooth: ON* |
| no CI-V: Serialport Function not CI-V? | *Data Device Set » Serialport Function: CI-V* |

A CI-V address other than A4 is picked up from the radio's own reports, while
CI-V Transceive is on.

![Over Bluetooth, VOLUME is the IC-705's AF gain](icom/29-bt-volume.svg)

**Tried on an IC-705**: the pairing with its passkey, the link, the frequency
and the memories. **Not yet checked** — a log is very welcome:

- the S-meter, the PTT and the levels over Bluetooth;
- that the knob comes back by itself after the radio is switched off and on;
- whether the radio drops an over when the link goes.

The spectrum and waterfall are not part of this firmware: Icom documents the
scope's data for the network and USB only, not for Bluetooth. Over the
network, use `vfo-knob-icom`.

## The IC-7300MK2

[@s53zo](https://github.com/s53zo) added its 48 kHz LAN audio and its squelch
on the knob ([#59](https://github.com/Guru-RF/VFO-Knob/pull/59)), and tried
them on their own radio: first with a LAN bench client, then with the knob
itself, on release v1.37.0
([their report](https://github.com/Guru-RF/VFO-Knob/pull/59#issuecomment-7984967109)).

**Tried on the radio, with the knob:** clear, steady reception for a full
fifteen minutes on good WiFi (a very weak signal had dropouts), the audio back
by itself after reconnecting, tuning from the knob and from the radio, USB,
LSB, CW, AM and FM, FIL1 to FIL3, the preamp, the AGC, the S-meter, and the
squelch, set from the knob and read back.

**Not yet tried on the radio: the PTT and transmit audio.** The firmware has
both, the same as for the other Icoms. They were tested on a PC, against a
stand-in for the radio: the key and the unkey, the microphone at 48 kHz,
packets lost, a link lost during an over. That shows what the knob sends, not
what the radio makes of it. So make your first over a short one: into a dummy
load, at low power, the radio's time-out timer set and the radio within reach.
How it went is very welcome to know.

What is its own:

- the radio refuses 24 kHz audio and takes 48 kHz: 20 ms of mono PCM in two
  packets, 682 and 278 samples. The knob converts between that rate and its
  own 24 kHz;
- the knob does **not switch the modulation input**: set it to LAN on the radio
  (see [Transmitting](#transmitting)). It does read it, and its log says what
  the radio's DATA OFF MOD and DATA MOD are set to;
- the knob does **not read the memories**, so there is no memory mode;
- the tuner and the RX ANT input are not offered: they switch relays;
- the knob can wake it from standby, but offers no **STANDBY**
  ([Standby](#standby-switching-the-radio-on-and-off)).

## Not yet tried

The IC-7760 and IC-905 still await hardware tests. For both:

- the knob does **not switch the modulation input**: set it to LAN on the radio
  (see [Transmitting](#transmitting)). It does read it, and its log says what
  the radio's DATA OFF MOD and DATA MOD are set to;
- the knob does **not read the memories**, so there is no memory mode;
- on the IC-7760 the antennas and the tuner are not offered: they switch
  relays;
- the IC-905 has no RIT, so its face has no RIT either; its 0.5 W on 3 cm
  shows as % rather than watts, and its SWR reads only from 1 W forward: on
  13 and 6 cm above about half power, on 3 cm not at all;
- on the IC-7760, if the radio will not say whether MAIN or SUB is selected,
  the knob does not key at all rather than key the wrong receiver.

The knob's log says what the radio refused, which is what is needed to finish
the job: if you have one of these radios, a session's log is very welcome.

## From a computer

With the radio connected, the knob's page opens on the radio's controls, in its
colours, and the same for other programs — a logbook reading the frequency, or
anything setting it with a URL:

```
GET /api/radio                        the state, as JSON
GET /api/radio/set?freq=14074000      Hz, or MHz with a point (14.074)
    ...&mode=usb&filter=2&agc=mid&rfgain=80&power=50&tuner=on&rit=-120
    ...&squelch=30                    the IC-705's, IC-7300MK2's, IC-9700's and IC-R8600's, 0-100 %
```

With the IC-705, the IC-7300MK2, the IC-9700 and the IC-R8600 the page has a slider for the squelch as well.

Nothing there transmits, and no setting is taken while the radio is on the air.

## A Bluetooth headset

With the companion firmware on the knob's second chip, a Bluetooth headset can
be the knob's ear and microphone, and its call button the PTT: a press keys,
the next unkeys. The slab keeps PTT, with the headset's logo at its right
end — red while the headset has its microphone muted, when neither its button
nor the slab keys — and the knob's own microphone is off. Its battery shows
beside the logo, green, yellow or red, where the headset reports it
([its battery](headset.md#its-battery)). On the IC-R8600 the headset
just listens, as a speaker does. Pairing, the companion firmware and the boom
arm as the PTT: [the headset guide](headset.md).
A Bluetooth speaker plays the knob's audio with the jack, and you transmit
with the knob's own microphone: [the guide](headset.md#a-bluetooth-speaker).

![A Bluetooth headset connected: its button is the PTT](icom/18-headset.svg)

## Locking the knob

Hold the S-meter for the address card, let go, and tap **LOCK**, which has
come up over the S-meter. A padlock shows at the top of the arc. A turn tunes
nothing, a tap or a swipe opens nothing, and nothing keys: not the slab, nor a
headset's button or its boom arm. Unkeying is never locked: on the air, a tap
on the slab or the headset's button still unkeys. The padlock goes red for a
moment when it refuses something. A question the knob asks still takes its
answer.

To lock the rest and keep the PTT, tick **The lock leaves the PTT** under
**Audio** on the configuration page. Locked, the slab, a headset's button and
its boom arm then key and unkey as unlocked, while a turn, a tap elsewhere
and a swipe stay locked, and a hold on the slab opens no antennas.

To unlock, hold the S-meter again and tap **UNLOCK**. With no link it is over
the warning. A restart unlocks too.

| The card's LOCK | Locked |
|---|---|
| ![Hold the S-meter for the card, then tap LOCK](icom/26-lock.svg) | ![Locked: the padlock at the top of the arc](icom/27-locked.svg) |

## Another firmware

Hold the S-meter for the address card, then hold it again for three seconds
until the knob buzzes, and turn: see [the setup guide](setup.md#back-to-the-setup-firmware-from-any-radios).
