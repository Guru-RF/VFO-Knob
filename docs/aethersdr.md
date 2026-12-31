# The AetherSDR firmware

`vfo-knob-aethersdr` is a dial for [AetherSDR](https://github.com/aethersdr/AetherSDR),
talking to it over **TCI**, AetherSDR's own control protocol — so the knob is
not polling, it is told. Tune at the desktop and the knob follows; turn the
knob and the desktop moves. Audio comes from AetherSDR to the knob's jack, and
the knob's microphone goes back — or AetherSDR's own, the computer's, with
the knob for its PTT. Its face wears AetherSDR's dark theme.

The pictures are the knob's own screens, drawn from the firmware's texts and
layout (`tools/mkdocs.py`); the orange marks are what your hand does.

Tap the S-meter to cycle through Classic, Combined (with PTT) and Panorama
(larger plot, no touch PTT). The knob asks for AetherSDR’s type 4 waterfall
rows with `spectrum_event:on` and keeps the dial in place until a row arrives.
Hold the plot and turn the dial to adjust the span within the received range.
The configuration page saves a default span and per-band overrides.
Classic stops the stream with `spectrum_event:off`.

## Two ways to connect

- **The USB-C cable (preferred).** Plugged into the computer running
  AetherSDR, the knob is a USB network adapter: it hands the computer an
  address and talks TCI over the cable. Windows 10 (1903 or later), Windows 11,
  macOS and Linux need nothing installed. The knob looks for the computer as
  it starts: one already running on its battery stays on WiFi when it is
  plugged in, until **Reboot** on its page, with the cable in, starts it on
  the cable.
- **WiFi.** Set an SSID and the AetherSDR computer on the configuration page,
  and power the knob from any charger, or run it on its battery.

**The USB-C socket only works one way round.** The other way it reaches the
board's second chip, the knob finds no computer, and says so. Turn the plug
over. Unplugged, on its own battery, there is no cable to turn: the knob says
nothing of it and goes to WiFi.

![FLIP USB-C: turn the plug over](aethersdr/02-flip.svg)

## First run

1. In AetherSDR, enable the **TCI server** — the `TCI` panel in the button bar
   — and set it to start by itself in Settings, so the knob finds it every time.
2. Over the cable, open **`http://10.55.42.1`** — user `admin`, password
   `admin` — and change the password: the page nags until you do, since it can
   key a transmitter. Over WiFi it asks for a password of the knob's own first,
   8 to 32 characters, and shows nothing else until it has one.
3. For WiFi, set the SSID and the AetherSDR computer. That host is only for
   WiFi: over the cable the knob always talks to the computer it is plugged into.
   Up to four computers can be listed, each with a name for the dial.

Until AetherSDR answers, the knob says so, with its addresses. Over the
cable the computer's firewall is the usual reason, but check in this order:

1. **The cable.** The computer has `10.55.42.2` on the knob's adapter
   (`ipconfig` on Windows), and `http://10.55.42.1` opens the knob's page; if
   not, see the README's
   [If the page does not open](../README.md#if-the-page-does-not-open). On
   Windows, *Network Connections* (**Win+R**, `ncpa.cpl`) can show that
   adapter as *Ethernet 2* or another number, an *Unidentified network* —
   normal for a link with nothing behind it — with *RF.Guru VFO-Knob network*
   or *UsbNcm Host Device* under it.
2. **AetherSDR's TCI server** is on, on the port the knob's page has for it
   (50001 unless it was changed).
3. **The firewall.** The README's rule, in
   [If the knob says NO LINK](../README.md#if-the-knob-says-no-link), lets in
   the knob's address alone, on that port: paste it whole into a PowerShell
   opened as administrator. The firewall itself stays on.

[@k0jmamsat](https://github.com/k0jmamsat) confirmed that AetherSDR was
working over USB on Windows 11 in [#48](https://github.com/Guru-RF/VFO-Knob/issues/48).

![NO LINK, with the knob's addresses](aethersdr/03-no-link.svg)

## The internet over the cable

Over the cable the knob reaches the computer, and beyond it only if the
computer passes its traffic on. Tuning, transmitting and the page never need
the internet. The time does: the clock screensavers say **NO TIME YET** until
they have it. So do the knob's own update checks; without them the page
checks for it. From 1.24.2 the knob sends the computer everything not meant
for it, and asks Cloudflare's and Google's name servers (1.1.1.1, 8.8.8.8).
The computer passes it on with NAT:

**Linux.** The first two last until the computer restarts. The third is only
for ufw, which drops forwarded traffic by default, and it stays:

```sh
sudo sysctl -w net.ipv4.ip_forward=1
sudo iptables -t nat -A POSTROUTING -s 10.55.42.0/24 ! -d 10.55.42.0/24 -j MASQUERADE
sudo ufw route allow from 10.55.42.0/24
```

**macOS**, not tried yet. `en0` stands for the Mac's own way to the
internet; `route get default` names it:

```sh
sudo sysctl -w net.inet.ip.forwarding=1
echo "nat on en0 from 10.55.42.0/24 to any -> (en0)" | sudo pfctl -a com.apple/vfoknob -f -
sudo pfctl -E
```

**Windows**, tried on Windows 11. Internet Connection Sharing does it, on
every edition, once it is pointed at the knob's addresses: out of the box it
gives the cable addresses of its own (192.168.137.x), and the knob would lose
the computer. First, from an administrator PowerShell:

```powershell
$p = 'HKLM:\SYSTEM\CurrentControlSet\Services\SharedAccess\Parameters'
Set-ItemProperty $p ScopeAddress 10.55.42.2
Set-ItemProperty $p ScopeAddressBackup 10.55.42.2
Restart-Service SharedAccess
```

Then **Win+R**, `ncpa.cpl`: the knob is the connection with **UsbNcm Host
Device** under its name. Right-click the one that has the internet (WiFi or
Ethernet), **Properties > Sharing**, tick **Allow other network users to
connect through this computer's Internet connection**, and under *Home
networking connection* choose the knob's. `ipconfig` should show 10.55.42.2 on
the knob's adapter; if it shows 192.168.137.1, untick the sharing, run
`Restart-Service SharedAccess`, and tick it again. Windows can forget the
sharing when it restarts; Microsoft's fix
([KB4055559](https://learn.microsoft.com/en-us/troubleshoot/windows-client/networking/ics-not-work-after-computer-or-service-restart)),
as administrator too:

```powershell
New-ItemProperty HKLM:\Software\Microsoft\Windows\CurrentVersion\SharedAccess EnableRebootPersistConnection -Value 1 -PropertyType DWord
Set-Service SharedAccess -StartupType Automatic
```

The knob needs no restart: the time comes within a few minutes. The knob
still offers the computer no route, so the computer's own traffic never goes
down the cable.

## The face

![The AetherSDR face, its parts named](aethersdr/01-face.svg)

| Part | Tap | |
|---|---|---|
| **S-meter** | hold: the address card, and **LOCK** | S-units, peak held a second; dBm under the reading |
| **Battery** | — | the knob's own, over the reading, while it runs on it: full to empty by the quarter, green from half its charge up, yellow under that, red at a fifth and below. None on USB power, nor on the air |
| **AGC** | the AGC editor | OFF, SLOW, MED, FAST |
| **RF.G** | — | greyed: AetherSDR's TCI does not carry the RF gain |
| **Band** | the band editor | the band's own frequency, on a tap on the panel |
| **Mode** | the mode editor | USB, LSB, CW, CW-R, AM, SAM, FM, NFM, DIGU, DIGL, RTTY |
| **Filter** | the filter editor | its width, on the side of the carrier the mode uses |
| **Frequency** | a digit: the tuning step | the underlined digit is the step; from 1 MHz up the digits under it stay as they are |
| **Step, RIT** | RIT: its editor, 10 Hz a detent, the first onto the 10 Hz grid | RIT in amber when set |
| **Volume, mic gain** | their editors | the knob's own levels |
| **PTT** | key, and key off | see [Transmitting](#transmitting) |

Turn the knob to tune: a slow turn moves a step at a time, a flick crosses a
band. Band and mode change on a tap *on the panel*; filter, AGC, RIT, volume
and mic gain apply as you turn, and any tap closes them.

![MODE: USB](aethersdr/04-mode.svg)

Swipe from the right for the DSP: the noise blanker (**NB**), noise reduction
(**NR**), automatic notch (**ANF**) and, in CW, the audio peak filter
(**APF**), each lit when on and dimmed when off. Turn to one; a tap switches
it, and the menu stays. Their levels stay as AetherSDR has them. Before
AetherSDR has said which it has, the swipe opens nothing.

![DSP: NB, off](aethersdr/11-dsp.svg)

Unplugged, the knob runs on its own battery and shows its charge at the top
of the arc, as a phone does — on every firmware's face. On USB power the
charge cannot be read: a knob that has run on its battery shows a green bolt
there instead, as the cable charges it, and one that never has shows
nothing. The address card says which: **battery 85 %**, or **on USB power**.

![On its own battery: the knob's charge at the top of the arc](aethersdr/08-battery.svg)

## Another computer

On WiFi, with more than one computer listed, swipe up: turn to one, tap the
panel, and the knob restarts into it. Over the cable there is no choosing — the
cable reaches one computer.

![RADIO: shack-pc, LAN](aethersdr/05-radio.svg)

## Transmitting

**PTT** is a toggle: tap to key, tap again to unkey. It keys as the finger
lifts from a tap — a swipe that starts on it never keys — and on the air a
touch unkeys at once. The face turns to transmit: SWR across the left half,
forward power across the right, the microphone on the thin inner ring, the mic
level on AetherSDR's own scale.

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

![On the air: SWR 1.3, 50 W of 100](aethersdr/06-tx.svg)

### With the computer's microphone

Until set, the knob transmits its own microphone, or a Bluetooth headset's.
To transmit with AetherSDR's own microphone input instead — a USB microphone
on the computer, say — set **Transmit with** to **AetherSDR's own microphone**
under **Audio** on the configuration page. The knob's PTT then keys AetherSDR
as a foot switch would: AetherSDR transmits from its own input, and the
knob's microphone stays off. The mic level on the face is AetherSDR's either
way, so it shows the computer's microphone. It applies from the next time you
key.

The transmit time-out is the radio's own: set it in AetherSDR, *Radio Setup →
TX → Timeout*. The radio enforces it itself, so it holds even if the knob, the
link or the computer does not.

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

![A Bluetooth headset connected: its button is the PTT](aethersdr/07-headset.svg)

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
| ![Hold the S-meter for the card, then tap LOCK](aethersdr/09-lock.svg) | ![Locked: the padlock at the top of the arc](aethersdr/10-locked.svg) |

## Another firmware

Hold the S-meter for the address card, then hold it again for three seconds
until the knob buzzes, and turn: see [the setup guide](setup.md#back-to-the-setup-firmware-from-any-radios).
It needs WiFi: over the cable the knob says so and carries on.
