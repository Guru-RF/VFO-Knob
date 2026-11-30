# The SVXConnect firmware

`vfo-knob-svxconnect` turns the knob into a node on an
[SvxLink](https://www.svxlink.org/) reflector — no radio at all: the knob's
microphone and the jack are the station. It speaks the reflector's protocol 3.0,
with the reflector's own TLS and a client certificate, and Opus audio both
ways — or, for a reflector that still logs stations in that way, the older
protocol 2.0, with a callsign and a password
([below](#a-reflector-with-passwords-protocol-2)). It is a port of
[SVXConnect-CLI](https://github.com/Guru-RF/SVXConnect-CLI)'s
reflector client, in [SVXConnect](https://svxconnect.app/)'s colours.

The pictures are the knob's own screens, drawn from the firmware's texts and
layout (`tools/mkdocs.py`); the orange marks are what your hand does.

## First run

Open the knob's configuration page — hold a finger on the S-meter until the
knob clicks, and browse to the address on the card; user `admin`, password
`admin`; the page first asks for a password of the knob's own, 8 to 32
characters, and shows nothing else until it has one.

1. Set the WiFi, and the **reflector**: its name, not its host — `be.svx.link`
   is found through its SRV record.
2. Under **Station**, give your callsign and an email address; the location and
   position are for the reflector's map.
3. Press **Request certificate**. The knob makes its key (a few seconds), sends
   the reflector a certificate request, and keeps asking every 30 s until the
   sysop has signed it — then it logs in by itself. The certificate renews by
   itself; the key never changes, because the reflector knows the callsign by it.
   With an SD card in the knob, the key and the certificate are kept on it; while
   that card does not answer (**NO SD CARD**) the knob makes no new key, until
   you choose **Carry on without the SD card** on the configuration page.

## A reflector with passwords (protocol 2)

Some reflectors have no certificates: their sysop gives each station a
callsign and a password instead — SvxLink's protocol 2.0. For one of those:

1. Set the **reflector** as its sysop gives it — often an address and a port,
   `192.0.2.10` and `5300`, say.
2. Under **Station**, choose **Login: Protocol 2: callsign and password**, and
   give the callsign and the password exactly as the sysop wrote them. There
   is no certificate to ask for, and no email address.
3. Press **Save**. The knob logs in again at once — a new reflector takes its
   next boot — and the page's **Login** section says *protocol 2, a password
   set*.

The password stays on the knob, kept with its other settings (on the SD card,
with one in it). The configuration page never shows it again — only whether
one is set; type a new one to change it, or tick **Clear the password**. The
knob never sends the password itself either: it answers the reflector's
challenge with an HMAC-SHA1 of it.

Everything after the login goes in the clear, though, the audio too: anyone
on the way between the knob and the reflector can listen in, or tell what was
said when. Choose protocol 3 wherever the reflector has it.

When the reflector says **access denied**, the callsign is not one it knows,
the password is not that callsign's, or the callsign is logged in already
from somewhere else.

## The face

The radio face, read differently:

![The SVXConnect face, its parts named](svxconnect/01-face.svg)

| Part | Tap | |
|---|---|---|
| **The arc** | hold: the address card, and **LOCK** | the received audio in dBFS, and in transmit the microphone |
| **Battery** | — | the knob's own, over who is talking, while it runs on it: full to empty by the quarter, green from half its charge up, yellow under that, red at a fifth and below; on the air too. None on USB power |
| **Who is talking** | — | with where they are when the reflector publishes it, or who spoke last and how long ago |
| **Lock** | on, off | the talkgroup stays: no busier talkgroup takes you away, no quiet spell drops you to monitoring, and the others are not heard. The dial still switches, and the talkgroup it turns to is locked in its turn |
| **Talkgroup** | — | `TG n`, its name from the reflector's portal where the frequency is, the reflector under it |
| **Mute** | on, off | the speaker off; the talkgroup still selected, who is talking still shown |
| **Link** | — | **connected**, **connecting** or **disconnected** |
| **Volume, mic gain** | their editors | the knob's own levels |
| **PTT** | key, and key off | see [Transmitting](#transmitting) |

Unplugged, the knob runs on its own battery and shows its charge at the top
of the arc, over who is talking, as a phone does — on the air too. On USB
power the charge cannot be read: a knob that has run on its battery shows a
green bolt there instead, as the cable charges it, and one that never has
shows nothing. The address card says which: **battery 85 %**, or **on USB
power**.

![On its own battery: the knob's charge over who is talking](svxconnect/05-battery.svg)

## Talkgroups

Turn the knob: the next switchable talkgroup, one a detent.

![Turn: the next talkgroup](svxconnect/02-turn.svg)

Talkgroups follow SVXConnect's rules, set on the configuration page:
*switchable* ones are on the dial and heard only while selected, *monitored*
ones are heard and followed when there is traffic, a `+` after a monitored
number raises its priority (`9990, 8++, 1745+`), the knob stays on a talkgroup
for a while after an over, and drops back to monitoring after a quiet spell, if
there is a monitored list to drop back to. A talkgroup can be in both lists.
With no lists set it steps through every talkgroup the reflector's portal
names.

## Transmitting

**PTT** is a toggle, as on the radios: tap to key, tap again to unkey. It keys
as the finger lifts from a tap, and on the air a touch unkeys at once. The
reflector's own announcement of your callsign confirms the key; on a busy
talkgroup it refuses you the floor, and the knob says so with the refusal
click. On the air the arc is the microphone.

To transmit only while a finger stays on it, tick **Hold the PTT to transmit**
under **Audio** on the configuration page; unticked, as the knob comes, PTT is
the toggle above. Ticked, a press that has stayed a tenth of a second in place
keys — a tap, or a swipe that starts on the slab, keys nothing — and the radio
unkeys 0.15 s after the finger lifts: the glass now and then loses a held
finger for a moment, and a finger back in place sooner is the same over. A
swipe, the link going, or the face taking the press from the finger — a
question coming up under it — unkeys at once. On the air some other way (a
headset's button), a press unkeys at once, as ever. The lock, a muted headset
microphone and a refused key hold as for a tap.

![On the air: the microphone at −12 dB](svxconnect/03-tx.svg)

## On an enhanced reflector

Where the reflector has a portal, the knob reads its talkgroup names (kept on
the SD card, refreshed daily) and follows its live feed for where each talker is.
The feed is a second connection to the same host; it can be switched off on
the configuration page.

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

![A Bluetooth headset connected: its button is the PTT](svxconnect/04-headset.svg)

## Locking the knob

Hold the arc for the address card, let go, and tap **LOCK**, which has come
up over the audio's reading. A padlock shows at the top of the arc. A turn
changes no talkgroup, a tap or a swipe opens nothing, and nothing keys: not
the slab, nor a headset's button or its boom arm. Unkeying is never locked: on
the air, a tap on the slab or the headset's button still unkeys. The padlock
goes red for a moment when it refuses something.

To lock the rest and keep the PTT, tick **The lock leaves the PTT** under
**Audio** on the configuration page. Locked, the slab, a headset's button and
its boom arm then key and unkey as unlocked, while a turn, a tap elsewhere
and a swipe stay locked, and a hold on the slab opens no antennas.

To unlock, hold the arc again and tap **UNLOCK**. With no link it is over the
warning. A restart unlocks too.

| The card's LOCK | Locked |
|---|---|
| ![Hold the arc for the card, then tap LOCK](svxconnect/06-lock.svg) | ![Locked: the padlock at the top of the arc](svxconnect/07-locked.svg) |

## Another firmware

Hold the arc for the address card, then hold it again for three seconds until
the knob buzzes, and turn: see [the setup guide](setup.md#back-to-the-setup-firmware-from-any-radios).
