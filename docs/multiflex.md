# The FlexRadio firmware

`vfo-knob-multiflex` talks to a FLEX-6000 or FLEX-8000 itself, over the
radio's own API — no SmartSDR, no AetherSDR, no computer. The knob is one of
the radio's MultiFlex stations, beside SmartSDR, AetherSDR or a Maestro, in the
Maestro's colours: on the LAN, or through **SmartLink** for a radio away from
home.

The pictures are the knob's own screens, drawn from the firmware's texts and
layout (`tools/mkdocs.py`); the orange marks are what your hand does.

As its own station, the knob uses the slice’s panadapter FFT over VITA-49.
Tap the S-meter to cycle through Classic, Combined and Panorama. Classic
requests one frame per second, because the radio refuses zero. Combined keeps
touch PTT and Panorama hides it. Hold the plot to adjust the span with the
dial, or save a default and band overrides under **Spectrum & waterfall**.
The window fits within the panadapter’s coverage. When dialling for another
station, the knob keeps the Classic dial and leaves that station’s display
alone.

## Before you start: the radio

**MultiFlex** must be enabled on the radio. On the LAN the knob needs no login;
through SmartLink it logs in to your SmartLink account.

## Tell the knob where the radio is

Open the knob's configuration page — hold a finger on the S-meter until the
knob clicks, and browse to the address on the card; user `admin`, password
`admin`; the page first asks for a password of the knob's own, 8 to 32
characters, and shows nothing else until it has one.

- **On the LAN:** a FlexRadio announces itself on its network, and the knob
  listens. Under **FlexRadio**, **On this network** lists every one it hears —
  its name, model, address, and who is on it — and **Add** puts one in the
  list above, its name and address filled in; **Save** keeps it. Or type the
  radio's IP address and port `4992` yourself: a radio on another subnet, or
  reached over a VPN, is not heard. Up to four radios, with a name each for the
  dial.
- **A new knob,** with no address yet: swipe up on the dial. After **NO
  ADDRESS** come the radios it hears on the LAN; tap the panel on one and it
  joins the list, in use, and the knob restarts into it.
- **Through SmartLink:** under **SmartLink**, your account's email address and
  password, and **Log in to SmartLink**. The password goes to FlexRadio's login
  service and is not kept: the knob keeps the login it is given, until you log
  out there. Your radios are listed, each with **Use now**; with **Offer these
  radios on the knob** they come after the LAN ones on the dial.

Until the radio answers, the knob says so, with its own addresses:

![NO LINK, with the knob's addresses](multiflex/06-no-link.svg)

## Your own station, or the dial for one

At the start, with other stations already on the radio, the knob asks what to
be — turn, and tap the panel:

- **STATION OWN** — a station of its own: its own slice, which the radio gives
  back where it was after a restart; its own audio both ways, as Opus over WiFi,
  so the knob's jack and microphone are the station; its own transmit
  settings.
- **DIAL FOR** *station* — the dial and PTT for a station already there, like a
  FlexControl on its computer. The knob tunes that station's active slice and
  follows when its operator clicks another; PTT keys that station, with that
  station's microphone. The knob plays no audio.

The last choice is offered first, and taken after 30 s without an answer; with
nobody else on the radio the knob does not ask. Through SmartLink the knob is
always its own station.

![DIAL FOR: thinkstation](multiflex/02-station.svg)

## The face

![The FlexRadio face, its parts named](multiflex/01-face.svg)

| Part | Tap | |
|---|---|---|
| **S-meter** | hold: the address card, and **LOCK** | S-units, peak held a second; dBm under the reading |
| **Battery** | — | the knob's own, over the reading, while it runs on it: full to empty by the quarter, green from half its charge up, yellow under that, red at a fifth and below. None on USB power, nor on the air |
| **AGC** | the AGC editor | FAST, MED, SLOW, OFF |
| **RF.G** | the RF gain editor | the panadapter's RF gain, −8 to +32 dB |
| **Band** | the band editor | the band's own frequency, on a tap on the panel; after 6m, the radio's own bands above it — see [Above 6 m](#above-6-m-2-m-and-transverters). On a transverter its name |
| **Mode** | the mode editor | USB, LSB, CW, AM, SAM, FM, NFM, DIGU, DIGL, RTTY |
| **Filter** | the filter editor | its width, on the side of the carrier the mode uses |
| **Frequency** | a digit: the tuning step | the underlined digit is the step; from 1 MHz up the digits under it stay as they are. From 1 GHz four MHz digits and 100 Hz the last, from 10 GHz the "10" ahead of them |
| **Step, RIT** | RIT: its editor, 10 Hz a detent, the first onto the 10 Hz grid | RIT in amber when set |
| **Volume, mic gain** | their editors | the knob's own levels |
| **PTT** | key, and key off; hold: the antennas | see [Transmitting](#transmitting) and [The antennas](#the-antennas) |

Turn the knob to tune: a slow turn moves a step at a time, a flick crosses a
band. Band and mode change on a tap *on the panel*; filter, AGC, RF gain, RIT,
volume and mic gain apply as you turn, and any tap closes them.

![RF.G: +8 dB](multiflex/05-rfg.svg)

Unplugged, the knob runs on its own battery and shows its charge at the top
of the arc, as a phone does — on every firmware's face. On USB power the
charge cannot be read: a knob that has run on its battery shows a green bolt
there instead, as the cable charges it, and one that never has shows
nothing. The address card says which: **battery 85 %**, or **on USB power**.

![On its own battery: the knob's charge at the top of the arc](multiflex/17-battery.svg)

## Above 6 m: 2 m and transverters

After 6m the band editor goes on to the radio's own bands above it, in order
of frequency ([#52](https://github.com/Guru-RF/VFO-Knob/issues/52)):

- **2m** on a **FLEX-6700**: its own 2 m. The knob lands on 144.200 MHz, and
  the dial goes from 135 to 165 MHz, the 6700's receive range.
- **Each transverter set up in SmartSDR** and shown **Valid** there
  (**Settings → Radio Setup → XVTR**), by its name, landing on its **RF Freq**:
  70 cm, 23 cm, 13 cm, 3 cm, whatever the radio has, up to 99999.999 MHz, the
  face's last digit.

![Past 6 m: the radio's own bands](multiflex/22-xband.svg)

The knob sets nothing up. It makes, changes and deletes no transverter, and it
lists only the ones the radio reports: none of its own, and no band plan. So
set the transverters up in SmartSDR, as its user guide shows (*How to
Configure Transverters*): the name, up to four characters, the RF and IF
frequencies, the LO error, Max Power and RX Only. One added, changed, no
longer valid or deleted while the knob is connected is taken as the radio
reports it, and on every reconnect the radio reports them all again.

On a transverter the band's place shows its name, as the panadapter does in
SmartSDR, and the readout every digit down to 100 Hz: 1296.000.0, or from
10 GHz 10368.100.1.

![On a transverter: its name, every digit to 100 Hz](multiflex/23-xvtr.svg)

The dial tunes on from there, as on HF. The radio's API does not say where a
transverter's band ends, so the knob does not guess: where the radio refuses
a frequency — past the band's edge, between two bands, or on a band the radio
does not have — the dial goes back to where the radio has the slice, and the
face says **OUT OF RANGE** for 3 s. On the 6700's own 2 m the dial stops at
135 and 165 MHz.

Some frequencies belong to two bands: on a FLEX-6700, its own 2 m and a 2 m
transverter, or two transverters with the same RF Freq. Their hint says
**radio picks**. Two that land on the same frequency are listed once: the
6700's own 2 m first, otherwise the first in SmartSDR's order. The knob asks
the radio for the frequency, as SmartSDR's direct entry does, and the radio
picks the band, as SmartSDR's user guide describes (*Multiple Copies of a
Band*): the one the panadapter is on if it covers the frequency, otherwise the
one used last. To be sure of one in particular, choose it once with SmartSDR's
band button. The knob shows the name of the one the radio picked.

**Listen only.** On these bands the knob only receives. PTT, **TUNE** and
**ATU** are refused there with **LISTEN ONLY**, and the knob sends nothing for
them. Choosing one of these bands changes nothing else: no transverter
setting, drive, power, antenna or offset. SmartSDR, a Maestro and the radio
itself transmit there as they are set up to. HF and 6 m are as ever.

![PTT on a transverter: the knob only listens](multiflex/24-listen.svg)

The knob learns the model from the radio: on the LAN from the radio's own
broadcast, the one the configuration page lists radios from, and through
SmartLink from the account's list. A FLEX-6700 on another subnet or behind a
VPN is not heard, so the knob does not show its 2 m, but it still offers its
transverters.

Not offered, for now:

- a transverter whose RF Freq is 54 MHz or below, such as a 6 m one. On the
  knob it would be the radio's own 6 m.
- 4 m, which FlexLib marks for the FLEX-6500 and FLEX-6700. The dial stops at
  54 MHz on HF and 6 m, as before.
- 2 m on any radio but the FLEX-6700. FlexLib gives no other model one, the
  FLEX-6700R included.
- a transverter that SmartSDR does not show as **Valid**.

This is written from FlexRadio's documentation and FlexLib, and tried
against a simulated radio on the LAN only: not yet on a FLEX-6700, with a
transverter connected, or through SmartLink. Please say how it goes on yours.

## Swipes

| Swipe | Opens |
|---|---|
| **From the right** | the menu: **TUNE**, a carrier at the tune power, for an external tuner or to check SWR — PTT stops it, and it stops by itself after 30 s; **ATU**, one cycle of the radio's tuner; **MEM**, the tuner's memories, lit when on — a tap switches them and the menu stays; then the slice's DSP, **NB**, **WNB**, **NR**, **ANF**, and **APF** in CW, each switched as MEM is. It opens on MEM: TUNE and ATU are a turn one way, the DSP the other |
| **Down** | RX: LOCAL or a web SDR, when the knob has some; then the antennas, RX ANT and TX ANT; and last, with memories on the radio, V/M |
| **From the left** | BALANCE, while a web SDR plays |
| **Up** | RADIO: another radio — on the LAN or through SmartLink |

| The menu | Another radio |
|---|---|
| ![MENU: MEM](multiflex/03-menu.svg) | ![RADIO: Lombardsijde, SmartLink](multiflex/04-radio.svg) |

The DSP switches the slice's noise blanker (**NB**), wideband noise blanker
(**WNB**), noise reduction (**NR**), automatic notch (**ANF**) and, in CW, the
audio peak filter (**APF**) on and off, as SmartSDR's buttons do: lit when on,
dimmed when off. Their levels stay as SmartSDR has them. The menu says
**DSP** over them, **MENU** over the tuner's.

![DSP: NR, on](multiflex/21-dsp.svg)

The same radio can be in the list twice, once on the LAN and once through
SmartLink: **LAN** or **SmartLink** under the name says which. Chosen, the
knob restarts into it. A radio heard on the LAN and not yet in the list comes
after the knob's own, marked **LAN**: chosen, it joins them.

![RADIO: Lombardsijde, heard on the LAN](multiflex/16-found.svg)

## The antennas

Hold **PTT** half a second, until the knob buzzes: in place of keying, the
slice's antennas come up — its receive antenna first, **RX ANT**, from the
slice's list: ANT1, ANT2, RX_A, RX_B, XVTA, XVTB on a FLEX-6600. Turn, and tap
the panel; then the transmit antenna, **TX ANT** (ANT1, ANT2, XVTA, XVTB), and
a tap on its panel again. A tap anywhere else leaves them as they were. The
swipe down has them too, after RX.

A tap on PTT is still PTT, and a press held half a second never keys, whether
the antennas come up or not. The glass now and then loses a held finger for up
to about 0.13 s; so that this is never taken for a tap, a tap keys 0.15 s after
the finger lifts, and two taps closer together than that are one press. On the
air a touch unkeys at once and no hold opens anything; and the knob switches no
antenna under power — one chosen meanwhile waits for receive.

| RX ANT | TX ANT |
|---|---|
| ![RX ANT: RX_A](multiflex/12-rx-ant.svg) | ![TX ANT: ANT1](multiflex/13-tx-ant.svg) |

## Memories

The radio's memories — the ones SmartSDR keeps — are on the dial as an Icom's
memory channels are. Swipe down to **V/M**, last of the swipe, and choose
**MEMORY**: the memory's name takes the frequency's place, and under it its
number, frequency, shift and tone. Turn, and the knob steps through all of
them, one a detent, in order of frequency, putting the slice on each with the
radio's own *memory apply* — its frequency, mode and filter — and then setting
the memory's shift and tone itself: *memory apply* leaves the transmitter's
offset where the last memory left it, which would send a repeater's over, or a
simplex one after it, on the wrong frequency. It starts on the memory the slice
is on, else the one it showed last, else the nearest; on a radio with none yet,
on the first one saved. **VFO** brings the dial back, simplex. Nothing moves
the slice while the radio is on the air.

The radio's memories have no groups: the band stands where an Icom's group
would. Tuned elsewhere — the slice moved from SmartSDR, say — the knob leaves
memory mode by itself, unless the slice landed on another memory; and with the
connection lost, it starts again on the VFO.

| V/M | A memory |
|---|---|
| ![V/M: MEMORY](multiflex/14-vm.svg) | ![ON0TEN, M02, 29.620 −0.1, T79.7](multiflex/15-memory.svg) |

## SmartLink

Through SmartLink the knob asks FlexRadio's server to introduce it to the
radio, then reaches the radio over TLS. The radio's certificate is its own,
self-signed: the knob pins it the first time, as AetherSDR does, and refuses a
different one until you log in again. After that it is the same station as on
the LAN, audio and PTT included. A radio reachable only by hole punching —
neither a forwarded port nor UPnP — is listed but not yet connected to.

## A web SDR beside the radio

A KiwiSDR, a Web-888 or an UberSDR can play beside the radio, following its
frequency, mode and passband — in CW the station on the dial is heard at the
receiver's own CW tone, as on its own page (below): add them under **Web SDRs**
on the configuration page, each with a **Test**, then swipe down and choose one. The radio is in
the left ear and the SDR in the right, both brought to the same loudness; the
SDR's S-meter is the thin blue line outside the radio's, its reading the blue
one under the radio's. The SDR is silent while you transmit.

A web SDR hears what it covers — a KiwiSDR or an UberSDR up to 30 MHz, a
Web-888 to about 62 MHz. Where it cannot reach the radio's frequency — 6 m on
a KiwiSDR — it goes quiet rather than play the top of its range: its thin
line goes, and *can't reach* takes its reading's place, in amber. It stays
logged in meanwhile, nothing sent to it at every turn of the dial, and plays
again the moment the radio is back within its range — unless its owner's
limit on idle listening has ended the session meanwhile (*time up*: choose it
again); the radio page and the configuration page say what it covers (*out
of range: it covers 0-30 MHz*). It keeps one of the receiver's channels all
the while: staying up there, choose LOCAL.

![6 m: the KiwiSDR beside it cannot reach it, can't reach in amber where its reading was](multiflex/18-sdr-out.svg)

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
| ![RX: Web-888](multiflex/07-rx.svg) | ![The SDR's S-meter in blue](multiflex/08-sdr.svg) | ![BALANCE: L \| R](multiflex/09-balance.svg) |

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

**PTT** is a toggle: tap to key, tap again to unkey. It keys 0.15 s after the
finger lifts from a tap — a swipe that starts on it never keys, and a press
held half a second opens [the antennas](#the-antennas) instead — and on the
air a touch unkeys at once. The knob says why when the radio will not transmit:
out of band, or another station on the air. The face turns red: SWR across
the left half, forward power across the right, the microphone on the thin
inner ring. Above 6 m and on a transverter the knob keys nothing: **LISTEN
ONLY** (see [Above 6 m](#above-6-m-2-m-and-transverters)).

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

![On the air: SWR 1.2, 80 W of 100](multiflex/10-tx.svg)

As a station of its own the knob is safe from losing power mid-over: the radio
stops a station's transmission when it leaves. As the dial for another station
it is not — that station is still there — so the radio's transmit time-out is
the backstop.

## The MIC profile note

The configuration page's **MIC profile note** is a note for you: the name of
the MIC profile you mean the knob's station to use, kept on the knob and shown
on the page. It is a note and nothing more. The knob does not select or load a
MIC profile, and sends the radio nothing about it — no profile command, no
VOX, DAX or PTT setting, nothing — so the radio's MIC profile, its audio, VOX,
DAX and PTT stay as they are. A note changes nothing the radio transmits.

As a station of its own, the knob has the MIC profile the radio gives its
station: SmartSDR keeps one per station since v3.5.8 (FlexRadio's change log,
SMART-9254). The knob does not choose one, and loads none.

Under **Note for the knob's own station**:

- **No note: the radio's default**, as the knob comes: the knob names none,
  and its station has what the radio gives it, as before.
- **A note: a MIC profile's name**: the name of a MIC profile made in
  SmartSDR, typed under **MIC profile name, as a note**. It takes a name of up
  to 40 plain ASCII characters, without `"`, `\`, `|`, `^`, `*` or `=`, and
  not starting or ending with a space; the page says so of another, and keeps
  the note it had.

**Save note** keeps the note on the knob's SD card with its other settings, so
it is there after a restart. **No note** and **Save note** clear it.

Why not loaded: FlexRadio's API, as documented, shows nothing of a MIC profile
before it is loaded, its VOX included, and has no way to load one with VOX kept
off. A load could turn VOX on for the knob's station, and no check made after
it could undo a transmission VOX had already started.

**VOX can key the radio.** A MIC profile carries the VOX setting as well as
the microphone's. With VOX on, sound at the radio's microphone, or DAX audio
from a computer, keys the transmitter by itself, without PTT from the knob —
FlexRadio's SmartSDR guide: past the VOX triggering level, "DAX will key the
radio". The knob does not check a profile's VOX, and does not stop it keying
the radio: look at its VOX in SmartSDR before a station uses it.

The profiles themselves are SmartSDR's, with these limits on what it can do
for the knob's station:

- **A profile chosen in SmartSDR is SmartSDR's.** SmartSDR keeps the MIC
  profile per station: one chosen there is chosen for SmartSDR's own station,
  not the knob's.
- **As the dial for another station**, PTT keys that station with its own
  microphone: its MIC profile is the one in use. Choose it there.
- **A profile's settings are shared.** Changing them in SmartSDR changes them
  for every station that uses that profile — the knob's too, if its station
  has it.

The page has the MIC profile note alone: no transmit or global profile.

### Trying it without transmitting

Checking the note needs no transmission: the knob never sends it to the radio,
so there is nothing to key for. Leave PTT alone throughout. With VOX on, sound
at a microphone or DAX audio can key the radio whatever the knob does, so look
at VOX in SmartSDR before you start.

1. Update the knob (**Check now**, then **Update now**, under **Firmware**) and
   open its configuration page.
2. **MIC profile note** shows **No note: the radio's default**.
3. Choose **A note: a MIC profile's name**, type the name of one of your MIC
   profiles, and **Save note**. The page says "Note saved", and that nothing is
   loaded or sent to the radio.
4. Reload the page, then restart the knob with **Reboot** on its page: the
   note is still there.
5. In SmartSDR nothing has changed: no profile loaded; VOX, DAX and the
   transmit settings as they were.
6. Type a name with a `*` in it and **Save note**: refused in red. Reload the
   page: the note as it was.
7. Choose **No note: the radio's default** and **Save note**: "Note cleared".
   After **Reboot** there is still no note.

Tell us on [#31](https://github.com/Guru-RF/VFO-Knob/issues/31) what you saw,
with the knob's firmware version, your radio and its SmartSDR version. No log
is needed for this.

## From a computer

With the radio connected, the knob's page opens on the radio's controls, and
the same for other programs:

```
GET /api/radio                        the state, as JSON
GET /api/radio/set?freq=14074000      Hz, or MHz with a point (14.074)
    ...&ant=3&txant=2                 the antennas, by place in the slice's lists, from 1
POST /api/radios/switch  to=1         another radio: the knob restarts into it
GET /api/flexfound                    the FlexRadios heard on the LAN, as JSON
GET /api/flexprofile                  the MIC profile note kept for the knob's station, as JSON ("" for none: the radio's default)
POST /api/flexprofile  mic=VFO-Knob   the note kept (empty: cleared), and nothing sent to the radio
```

## A Bluetooth headset

With the companion firmware on the knob's second chip, a Bluetooth headset can
be the knob's ear and microphone, and its call button the PTT: a press keys,
the next unkeys. The slab keeps PTT, with the headset's logo at its right
end — red while the headset has its microphone muted, when neither its button
nor the slab keys — and the knob's own microphone is off. Its battery shows
beside the logo, green, yellow or red, where the headset reports it
([its battery](headset.md#its-battery)). Pairing, the companion
firmware and the boom arm as the PTT: [the headset guide](headset.md).
A Bluetooth speaker plays the knob's audio with the jack, and you transmit
with the knob's own microphone: [the guide](headset.md#a-bluetooth-speaker).

![A Bluetooth headset connected: its button is the PTT](multiflex/11-headset.svg)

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
| ![Hold the S-meter for the card, then tap LOCK](multiflex/19-lock.svg) | ![Locked: the padlock at the top of the arc](multiflex/20-locked.svg) |

## Another firmware

Hold the S-meter for the address card, then hold it again for three seconds
until the knob buzzes, and turn: see [the setup guide](setup.md#back-to-the-setup-firmware-from-any-radios).
