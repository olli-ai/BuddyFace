# Drive mode: directions from the phone

The kit as a driving display: the next turn, how far, the street and the arrival time, over Bluetooth from an Android phone that is navigating with Google Maps; or the speed, the speed limit and the warnings of Waze. Tiếng Việt: [navigation.vi.md](navigation.vi.md).

[All docs](README.md) · [Repository README](../README.md)

---

**ESP32-S3 board only.** The phone runs **Buddy Nav**, our own app, in the `BuddyNav` folder next to this repository. It reads the notification Google Maps shows while navigating and sends it on. Google offers no feed of its own for this, so a change in Maps can break it.

## Set up the phone, once

1. Install and set up Buddy Nav as its `README.md` says.
2. Put the kit in drive mode: with the kit running, **hold BTN2 for 3 seconds**, until the screen changes; the Buddy in a helmet, "Open Buddy Nav" and the kit's serial appear. Holding BTN2 while switching the kit on works too. BTN2 is SW702; the board prints "IO21" beside it, though it is wired to IO1.
3. In Buddy Nav press **Kết nối** (connect). Do **not** pair the kit in the phone's own Bluetooth settings.
4. **Chạy thử** plays a made-up trip.

It also works with **Waze**: the kit then shows the speed, the speed limit and what Waze warns of,
with its distance. While Waze (or Google Maps) is leading somewhere, that and the next turn take
turns on the glass, three seconds each. Waze has no feed and its notification says nothing, so the
app reads these off Waze's own screen through Android's accessibility service. The arrow is a
picture there and is not read: the kit shows the distance and the street, and an arrow only when
the words name the turn. The phone's screen
must therefore stay on with Waze in front.

## Drive

1. Hold BTN2 for 3 seconds. Press **Kết nối** in Buddy Nav; "Phone connected" appears.
2. Start navigating in Google Maps or Waze. Set the trip before moving off.
3. To get the Buddy back, hold BTN2 for 3 seconds again, or switch the kit off and on.

| The glass says | It means |
| --- | --- |
| The Buddy in a helmet, Open Buddy Nav + serial | No phone is connected. |
| Phone connected / Open Waze or Maps | Connected, no trip running. A finished trip comes back here too. |
| An arrow, a distance, a street | The next turn. Amber from 100 m. Below: arrival time, and distance left when there is room. |
| A large number, km/h, a red ring with a number | Waze: the speed, red when over the limit, and the limit. `--`: Waze shows no speed (standing still, or no GPS). No ring: Waze shows no limit. |
| A road sign, and words below | What Waze warns of, and how far. An exclamation mark is a warning the app has no picture for: read the words. |
| A coloured ring round the edge | A conversation with the Buddy, [below](#talk-to-the-buddy). |
| Open Waze again on the phone | Waze is no longer on the phone's screen, so nothing can be read. |
| A ring in place of the arrow | The arrow for this turn has not arrived. Not a direction. |
| Phone disconnected | The link dropped during a trip. No arrow is shown, because the last one is out of date. After `CONFIG_BUDDY_NAV_LOST_S` (60 s) it goes back to waiting. |

## What it says

Short Vietnamese phrases, recorded beforehand and stored in the firmware (`CONFIG_BUDDY_NAV_SPEAK`, on unless turned off). Nothing is fetched while driving, and street names are not read out. The volume is the kit's own.

| When | It says |
| --- | --- |
| A phone running Buddy Nav connects | "Đã kết nối điện thoại." |
| 1 km before a turn, if it was farther off when first seen | "Còn một ki lô mét, rẽ trái." |
| 350 m before a turn, or nearer | "Còn ba trăm mét, rẽ trái." |
| 60 m before a turn, or nearer | "Rẽ trái." |
| Waze warns of something | "Phía trước ba trăm mét, có camera." Once each. |
| Two seconds at 3 km/h or more over Waze's limit | "Bạn đang chạy quá tốc độ." Again each minute it goes on. |
| The phone has been gone for 3 seconds during a trip | "Mất kết nối điện thoại." |

Which way to turn comes from the words the phone sends or, failing those, from the shape of the arrow (`main/nav_turn.c`). When neither is clear it says "Đến chỗ rẽ" (you are at the turn) and names no side. When the phone does not say how far the turn is, it says once what comes next ("Tiếp theo, rẽ phải"), and nothing if it does not know the side either. Google Maps and Waze speak on the phone as well; mute one of the two.

## Talk to the Buddy

`CONFIG_BUDDY_NAV_TALK`, on unless turned off. The kit joins the one network it was set up on, if that is in range. In a car this has to be the phone's hotspot: give the hotspot the name and password of that network, or run the kit's setup again on the hotspot. Without the network the directions and the spoken phrases work as before.

Once it is ready, `Say "Jarvis"` appears at the foot of the waiting screen. Say it, or press BTN2 briefly; a 3 second hold still leaves drive mode. The colour of the ring round the edge says what is going on: grey connecting, green listening, amber thinking, blue speaking, red an error. A direction comes first: the Buddy stops at its next pause, or after about a second without one, and says the rest once the direction is out. The microphone is not listened to meanwhile.

Drive mode is a boot of its own: no face, broker connection or sleep runs in it, and Wi-Fi only for the conversation. The protocol has no pairing, so while no phone is connected anyone in range could connect and send directions. Whatever the phone sends is never written to the log.

**Buddy Nav only.** The kit disconnects any other app that writes to it, since there is one connection to have. There is no iPhone app.

## Try it without driving

| What | Command | Needs |
| --- | --- | --- |
| The packet rules, what is said and when, and the trip below through them | `bash tools/nav_check.sh` | a C compiler |
| Every screen, as pictures | `bash sim/build.sh sim/frames` once, then `FACE_ROT=0 bash sim/nav.sh out/` | a C compiler |
| A made-up trip over real Bluetooth | `python tools/nav_sim.py` (`--drop` to vanish half-way) | a kit in drive mode, a PC with Bluetooth, `pip install bleak` |

## The packets

The route and arrow packets are those of [chronos-esp32](https://github.com/fbiego/chronos-esp32) 1.9.1 (MIT), a library for home-made watches; `D5` is ours. The kit advertises the Nordic UART service `6e400001-b5a3-f393-e0a9-e50e24dcca9e`; the phone writes to `…0002`. The kit sends nothing back.

A packet is `AB`, a 16-bit big-endian length of what follows it, `FE` or `FF`, a command, and data. One longer than a Bluetooth write arrives as its first 20 bytes and then a counter and 19 bytes at a time.

| Command | Offset | What |
| --- | --- | --- |
| `EF` directions | 5 | `80` on a trip, `00` none |
| | 6 | 1 if an arrow goes with it |
| | 8–11 | checksum naming the arrow |
| | 12… | six zero-terminated UTF-8 texts: title (usually the distance to the turn), time left, distance left, arrival, street or instruction, and one left empty |
| `EE` arrow | 6 | part 0, 1 or 2 |
| | 7–10 | its checksum |
| | 11–106 | 96 bytes; together 48x48, one bit a dot, most significant first |
| `D5` speed | 5 | `80` Waze is on screen, `40` it is not |
| | 6–7 | speed, big-endian; `FFFF` unknown |
| | 8 | speed limit, 0 unknown |
| | 9 | bit 0: miles |
| | 10 | the sign, `nav_sign_t` in `main/nav.h`; 0 none |
| | 11… | two zero-terminated UTF-8 texts: distance, words. Sent every 2 s; dropped by the kit after 8 s without one |
| `CA` hello | 5–7 | `00 00 01`, and nothing after it: Buddy Nav, first thing on every connection. Without it (or a `D5`) the other packets are not listened to |

`main/nav.c` takes these apart, `main/nav_ui.c` draws, and `main/nav_ble.c` is the radio. `main/nav_say.c` decides what to say and `main/nav_voice.c` plays it.

The phrases are made by `tools/bake_nav_voice.py` with [Piper](https://github.com/rhasspy/piper) and the voice `vi_VN-vais1000-medium`. To change one, edit the list there, run it, and commit `main/generated/nav_voice.bin` and `nav_voice_clips.h`. Credit for the voice: [LICENSE-THIRD-PARTY.md](../LICENSE-THIRD-PARTY.md).
