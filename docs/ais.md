# The AIS Radar firmware

`vfo-knob-ais` turns the knob into a radar of the ships round you, as [ADS-B
Radar](adsb.md) is of the aircraft. North is up, the middle is a harbour or
a place you choose, and the dial sets the range. The ships come from [Open
Waters](https://openwaters.io/ais/), with a free token of your own, or from
an [AIS-catcher](https://github.com/jvde-github/AIS-catcher) receiver of
yours. Each is an arrow along its course, coloured by its kind as the chart
plotters have them, and labelled with its name and speed. An AIS-SART, a
man-overboard device or an EPIRB is called out in red, and a ship you watch
for in gold. Tap a ship for its card: what it is, where it is bound, when.

The pictures are the knob's own screens, drawn from the firmware's texts and
layout (`tools/mkdocs.py`); the ships in them are made up. The orange marks
are what your hand does.

## First run

Install it from the setup firmware's list (**AIS Radar**, marked BETA), or
under **Firmware** on any firmware's configuration page — see
[the setup guide](setup.md). The knob needs WiFi with a way to the internet,
or to your own AIS-catcher.

Out of the box the middle is Westende, on the Belgian coast, and the ships
come from Open Waters — which needs a token. Until it has one the foot says
**no token**, in amber.

![No Open Waters token yet](ais/07-nokey.svg)

Open Waters' personal tokens are free: make an account at
[openwaters.io](https://openwaters.io/account/ais/tokens) and get one there.
Then open the knob's configuration page: tap the gear for the address card
(or hold a finger anywhere on the radar until the knob clicks), and browse
to the address on it. The user is `admin` and the password `admin`. The page
first asks for a password of the knob's own, 8 to 32 characters, and shows
nothing else until it has one. Under **Radar**:

| Setting | |
|---|---|
| **Middle** | a harbour by its name, from the knob's own list of Natural Earth's ports; or a place, its latitude and longitude in degrees, north and east positive — your station's, say, or a stretch of coast. Left empty: **Westende** |
| **Ships from** | **Open Waters** (a free token of your own) until set, or **your own AIS-catcher** |
| **Your Open Waters token** | pasted whole from openwaters.io, up to 1023 characters. The knob keeps it on its SD card, never logs it and never shows it again: the page says only that one is set. **Forget the token** removes it, from every copy |
| **Your AIS-catcher's address** | its web server's, started with `-N 8100`: `http://192.168.1.20:8100` |
| **Distances in** | nautical miles, kilometres or miles |
| **Show** | every ship and aid to navigation; ships only; or ships under way |
| **Asked every** | how often your AIS-catcher is asked, 2 to 60 seconds; 5 until set. Open Waters sends each ship as it is heard |
| **Harbours**, **Coasts and borders**, **The sweep** | on until turned off |
| **Call out these ships** | MMSIs or names, by comma: `205123000, PRINS FILIP, MSC*` — a `*` at the end for every name starting so |

**Save**, and the radar shows it at once. The page has no audio and no
Bluetooth for this firmware: the knob has no sound to give here. Under the
settings, **Data sources** names where the ships come from, with each
source's credit — see [Where the ships come from](#where-the-ships-come-from).

### From AISStream.io

The firmware before this one took its ships from AISStream.io, which has
announced that it shuts down on 31 December 2026; its keys do not work with
Open Waters. A knob that kept one drops it at its first start on this
firmware — off the card and every copy, never sent anywhere — and asks for
an Open Waters token instead: the foot says **no token** until it has one.
Everything else under **Radar** stays as it was, your own AIS-catcher above
all.

## The face

![The AIS Radar face, its parts named](ais/01-face.svg)

| Part | | |
|---|---|---|
| **The range** | turn the dial | across the radar, edge to edge from the middle: **12 NM** |
| **The rings** | — | a quarter, half and three quarters of the range; half of it written on its ring |
| **The compass** | — | a tick each 10°, longer every 30° and 90°; E and W at the edge |
| **The map** | — | coasts and borders, and the harbours as dots, named where there is room |
| **The ships** | tap: its card | under way, an arrow along its course; at rest, a dot; an aid to navigation, a diamond; a base station, a square. Labelled nearest first where there is room: the name (or the MMSI, before the name has come), then the speed — or **moored**, **at anchor**, **aground**, **stopped** |
| **The banner** | — | an emergency, or a ship on your list: what, and which; **+2** for more |
| **The sweep** | — | goes round every 3.6 s, as on a radar's screen |
| **The gear** | tap: the address card · hold 3 s: the firmware picker | see [The gear](#the-gear) |
| **The foot** | — | under the gear: where the ships come from and how many are on the radar, with the filter — **Open Waters • 9**, **AIS-catcher • 4**; the count alone where the line is too long for the glass — **4 moving**; what went wrong, in amber — **no token**, **token refused**, **over the limit** |
| **Battery** | — | the knob's own, under the range, while it runs on it |

The colours, by kind: cargo green, tanker red, passenger blue, high-speed
craft yellow, fishing salmon, pleasure craft violet, tugs, pilots and
the like (special craft) teal, aids to navigation pink, the rest grey. A
ship not heard for six minutes is drawn dimmed until it is heard again.

There is no PTT, and no swipe does anything: the whole glass is the radar's.
A finger held anywhere on it brings the address card, as the S-meter does on
a radio's face.

## The range

Turn the dial: a range a detent, with a click — 1, 2, 3, 5, 8, 12, 20, 30 and
50 NM (in kilometres 2 to 90, in miles alike). The coasts at the smallest
ranges are Natural Earth's at 1:50m, coarse next to a chart: the radar is for
what is round you, not for steering.

![Turn: the next range](ais/02-turn.svg)

## A ship's card

Tap a ship: its card comes up over the radar, a ring round the ship. Its
name; its kind and size; where it is bound and when it means to be there, in
gold; its speed and course; its status and draught; how far, and which way;
its MMSI and call sign. Tap again, anywhere, and it goes.

![Tap a ship: its card](ais/03-card.svg)

## Alerts

An AIS-SART, a man-overboard device or an EPIRB — or a ship whose status
says AIS-SART active — is always shown, whatever the filter: ringed red on
the radar, called out at the top in red, and the knob buzzes.

![An AIS-SART: called out in red](ais/04-emergency.svg)

A ship on your list (**Call out these ships**) coming into range is called
out at the top in gold, and the knob clicks.

![A ship you watch for: called out in gold](ais/05-watch.svg)

## Show

**Ships only** leaves the aids to navigation and base stations out; **ships
under way** the ships at rest too. The filter's word follows the count at
the foot. An emergency shows whatever the filter.

![Ships under way only](ais/06-moving.svg)

## The gear

**Tap the gear** for the address card — the firmware, the knob's power and
its addresses, for the configuration page — with **LOCK** on it, as on every
firmware. Tap it again, or wait, and it goes.

![Tap the gear: the address card](ais/08-card.svg)

**Hold the gear for three seconds**, until the knob buzzes: it asks
**FIRMWARE?**. Turn the knob for yes, and it restarts into the setup
firmware's list, the WiFi settings kept, to install another firmware. A tap,
or ten seconds of nothing, says no. With the card up, a finger held three
seconds anywhere on the radar does the same.

![Hold the gear three seconds: FIRMWARE?](ais/09-picker.svg)

With the source down and its warning over the radar, hold the gear or the red
warning itself: the radar's holds do nothing then.

## On its own battery, and the lock

As on [ADS-B Radar](adsb.md#on-its-own-battery): the knob's charge, or a
green bolt on USB, under the range; **LOCK** on the address card, the
padlock under the range while locked, the dial and the taps on the ships
refused, and the gear still bringing the card with **UNLOCK**.

## Where the ships come from

From [Open Waters AIS](https://openwaters.io/ais/), with a token of your own,
or from [AIS-catcher](https://github.com/jvde-github/AIS-catcher) on a
receiver of yours, its `/api/ships.json`. The radar is for what is round
you: **not for navigation**, as Open Waters says of its own.

Open Waters gathers the ships from government feeds, volunteers' receivers
and other networks, and its stream does not say which each ship came from:
the page's **Data sources** names them all, in the words
[Open Waters gives](https://openwaters.io/ais/faq/license/). Each source's
own terms apply.

- Contains data under the [Norwegian Licence for Open Government Data (NLOD)
  2.0](https://data.norge.no/nlod/en/2.0) distributed by the
  [Norwegian Coastal Administration](https://www.kystverket.no/sjotransport-og-havn/ais/tilgang-pa-ais-data/).
- [Data delivered by BarentsWatch](https://www.barentswatch.no/en/articles/api-terms-and-conditions/).
  AIS data from the Norwegian Coastal Administration under NLOD 2.0.
- Source: [Fintraffic / digitraffic.fi](https://www.digitraffic.fi/en/terms-of-service/),
  license [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
- Contains information from the Open Waters AIS volunteer database,
  available under the [Open Database License (ODbL) 1.0](https://opendatacommons.org/licenses/odbl/1-0/).
- Data: [AISHub contributors](https://www.aishub.net).
- [aisstream.io](https://aisstream.io), until it closes at the end of 2026:
  it has published no terms for reuse.

Open Waters says it cannot promise that every ship or every stretch of sea
is covered, and that from 1 January 2027 it loses AISHub and aisstream.io:
how many ships the radar shows depends on the receivers near your middle.

An AIS-catcher receiver of yours can be one of them, if you want it to.
AIS-catcher sends what it hears to Open Waters as one more output of its
own, beside the `-N 8100` the knob reads: the receiver does the sharing,
and the knob forwards nothing, whichever source it takes its ships from.
Add the output to the command your receiver already runs, as
[Open Waters' AIS-catcher instructions](https://openwaters.io/ais/ais-catcher/)
show: plain UDP needs nothing more, and MQTT or HTTP a station's token from
a free Open Waters account, which is not the knob's. It needs no other
hardware, and the radar works the same either way.

Open Waters is free for non-commercial use within its limits; commercial
use needs one of its plans, contributor access or its permission — see
[its terms](https://openwaters.io/terms/).

The knob keeps one connection open, its box a little wider than the radar's
range, and names itself to Open Waters as `VFO-Knob-AIS/<version>
(https://github.com/Guru-RF/VFO-Knob)`. After a connection ends it waits
before the next: seconds when it was lost, minutes when the token or the
subscription was refused, never less than Open Waters asks — at most twelve
tries a minute, under the twenty Open Waters allows an address. The radar
fills as ships report: the last positions Open Waters keeps are not asked
for, so a quiet sea may take a few minutes to fill.

Also:

- The radar: ADS-B Radar's, after Alex-developer's
  [ADSB-Radar](https://github.com/Alex-developer/ADSB-Radar).
- The map: [Natural Earth](https://www.naturalearthdata.com)'s coastlines,
  land borders and ports — public domain, in the knob's image
  (`tools/adsb_tables.py`, `tools/ais_tables.py`).
