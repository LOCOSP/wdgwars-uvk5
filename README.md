# WDGWARS firmware for the Quansheng UV-K5

Custom firmware for the classic Quansheng UV-K5 handheld radio. It is a fork of
[egzumer v0.22](https://github.com/egzumer/uv-k5-firmware-custom) that adds a redrawn
"HUD" user interface, a serial protocol for driving the receiver from a computer, and an
APRS mode that runs on the radio itself.

**Status: experimental, version 0.7.1.** Read [What is tested and what is not](#what-is-tested-and-what-is-not)
before you flash it. The short version: the interface, voice transmit and the serial
protocol work on a real radio; the APRS receiver decodes test packets on a bench but has
**not yet decoded a packet off the air**; APRS transmit has **never been tried on the
air**; and the two published images of this exact version have **not been flashed by us**
(a third build profile from the same source was).

![Main screen states, rendered by the host simulator](images/wdgwars-main.png)

*Main screen in different states. These are simulator renders, not photos of a radio.*

## Which radios this is for

This firmware is for radios built around the **DP32G030** microcontroller and the
**BK4819** RF chip, with a bootloader that accepts egzumer firmware:

| Radio | Works with this firmware |
|---|---|
| Quansheng UV-K5 (classic, original hardware) | Yes. This is the only model it was run on (bootloader 2.00.06) |
| Quansheng UV-K5(8), UV-K6, UV-5R Plus | Expected to work, same as egzumer v0.22. Not tested by us |
| Quansheng UV-K5 V3, UV-K1 and other newer revisions with a different MCU | **No. Do not flash.** Different processor, the radio will not start |
| Any other brand or model | No |

If egzumer v0.22 runs on your radio, this firmware is built for the same hardware. If you
are not sure which revision you have, do not flash it.

## Warnings

- **You can brick or damage your radio.** You flash this at your own risk. There is no
  warranty of any kind.
- **Back up your calibration first.** Every radio has individual calibration data in its
  EEPROM. If you lose it, the radio will not work properly and the data cannot be
  downloaded from anywhere. See [Before you flash](#before-you-flash).
- **Transmitting is your responsibility.** The radio can transmit on frequencies and at
  power levels that are illegal without a licence in most countries. APRS on 144.800 MHz
  is in the amateur band: you need an amateur radio licence and your own callsign to
  transmit there. Listening is fine.
- **This is not certified equipment.** It does not meet PMR446 or any other licence-free
  standard.

## The two images

Each release has two images. Every image comes in two file formats, see
[How to flash](#how-to-flash).

| Image | APRS | FM broadcast radio | Spectrum analyzer | PTT transmit | APRS transmit code |
|---|---|---|---|---|---|
| `wdgwars-0.7.1A-aprs-full` | yes, receive and transmit | no | no | normal | included |
| `wdgwars-0.7.1F-fm-full` | no | yes | yes | normal | not in the image |

- **A or F** There is not enough flash memory for everything. The A image has APRS and
  drops the FM broadcast receiver and the spectrum analyzer. The F image keeps both and
  has no APRS. The radio reports itself as `WDGWARS 0.7.1A` or `WDGWARS 0.7.1F`.
- Both images transmit with PTT exactly like egzumer.
- Receive-only images are no longer published. You can still build one with
  `ENABLE_RX_ONLY=1`: it refuses to transmit on any frequency. A profile with APRS
  receive, the spectrum analyzer and normal PTT (no APRS transmit) also fits, see
  [Building from source](#building-from-source).

Features removed from both images compared with stock egzumer: VOX and DTMF calling. The
A image additionally drops "scan range between VFO A and B" and "copy channel to VFO".

## What it adds to egzumer

### HUD interface

- **Main screen** Two fixed sections: VFO A always on top, VFO B always at the bottom.
  Each section has a black header bar with inverted text (VFO letter, memory number or
  band, `RX`/`TX`, power) and a large main value. A long bar marks the active VFO. The
  row between the sections shows squelch, signal level in dBm with an S-meter, or the
  microphone level while transmitting.
- **Channel names** The menu item `ChDisp` works as in egzumer: frequency, channel
  number, name, or name with the frequency in small type.
- **Status bar** Redrawn in the same style, with small signal bars. Shows `LINK` when a
  computer is talking to the radio over the serial protocol.
- **Menu** List on the left with the selected item on a black bar, the value on a dark
  panel on the right.
- **Spectrum analyzer (F image)** Redrawn: dark graph panel with segmented bars, large
  peak frequency and level, squelch threshold line. Scanning, measuring and keys are
  unchanged from egzumer.
- **RSSI history (F image)** A short graph of recent signal level in the middle row.
- **Boot screen** Plain text. It is shown only when the menu item `POnMsg` is set to
  `FULL`.
- **Roger beep** The `ROGER` setting of the `Roger` menu item sends a short stuttering
  tone sequence in place of the two-tone beep. `MDC` and `OFF` are unchanged.

All drawing is done in code. There are no bitmaps, because the radio has only 60 KB of
flash.

![Menu and APRS screens](images/wdgwars-menu.png)

![Spectrum analyzer](images/wdgwars-spectrum.png)

### Serial protocol for a computer

The programming cable can be used to read the receiver live and to tune it:

- stream of signal strength, squelch state and radio state
- remote tuning of the receiver
- fast sweep of up to 64 frequencies in one command (about 76 points per second)
- decoded APRS packets as text lines

The protocol has **no transmit command**. Details and a small Python client are in
[PROTOCOL.md](PROTOCOL.md) and `tools/k5host.py`. The protocol was designed for the game
WatchDogsGo NG on a uConsole, but any program can use it.

### APRS mode (A image only)

A separate mode that receives APRS (AX.25, 1200 baud AFSK) on the radio itself, without
a computer, sound card or TNC.

- **Enter:** press `F`, then `0` on the main screen. The radio tunes to 144.800 MHz
  narrow FM, turns off dual watch and scanning, and starts the decoder.
- **Leave:** `EXIT` from the station list. Your previous frequencies are restored.
- The decoder runs only while the mode is active. The station list and inbox are kept
  in RAM and are lost when the radio is switched off.
- While the mode is active there is no audio from the speaker.

Keys in APRS mode:

| Key | Action |
|---|---|
| `UP` / `DOWN` | select a station or message, scroll text |
| `MENU` | open or close details (raw packet, or message text) |
| `*` | switch between the station list and the inbox |
| `EXIT` | go back one level, leave the mode from the station list |
| `1` | write a message to the selected station  |
| `2`, then `MENU` | send a beacon now  |
| `F`, then `#` | APRS settings  |

- **Station list** remembers the last 6 stations and shows 5. Each line has the
  callsign, minutes since last heard, and `>` (heard directly) or `*` (heard through a
  digipeater).
- **Inbox** holds the last 4 messages addressed to the callsign stored in the radio.
  Without a callsign nothing is collected. Unread messages show as `+n` in the mode
  header and `!` in the status bar.
- **Display** lights up on every decoded packet, if the backlight is enabled in the menu.
- **Callsign** is set in the normal radio menu, item `APRSid`, or in the APRS settings.
- **The frequency** can be changed in the APRS settings, within 144.0125 to 145.9875 MHz.

### APRS transmit

For licensed amateur radio operators. You need a valid callsign.

- **Messages** Up to 67 characters, typed on the keypad (multi-tap, like an old phone:
  `2` = A B C 2 and so on; `UP` or `DOWN` ends the tap sequence so you can enter two
  letters from the same key; `*` deletes a character). One outgoing message at a time,
  up to three transmissions about 30 seconds apart, then `NO ACK`.
- **Beacon** Manual, or periodic every 1, 2, 5, 10 or 30 minutes. Off by default. The
  radio has no GPS: the position is a fixed text you enter in the settings.
- **Settings:** callsign and SSID, frequency, symbol, status text, path (direct,
  `WIDE1-1`, or `WIDE1-1,WIDE2-1`), beacon period, position, TX delay.
- Packets are sent with the destination `APZWDG` (experimental).

Limits built into the firmware. Every packet goes through one function that refuses to
transmit when:

- there is no syntactically valid callsign (the screen shows `NO CALL`)
- the frequency is outside 144.0125 to 145.9875 MHz
- the power level is not LOW, or the battery is low
- APRS mode was entered from the serial cable and not from the keypad
- the channel is busy (it then waits a random time and listens again)

Automatic transmissions (message acknowledgements and the periodic beacon) start only
after you have sent one beacon or message by hand in the current session. A software
timer cuts the carrier about 2.75 seconds after a packet starts. This timer runs on the
radio's own processor: it is not an independent hardware cut-off.

The firmware checks the callsign format only. It cannot check that the callsign is
yours. Using a callsign that is not yours is illegal.

### Fixes to egzumer

- The serial commands that read and write the EEPROM now check size and address range.
- The transmit power interpolation in the lower half of each band used a wrong formula.
- The welcome text read from the EEPROM is now always terminated.

A build with none of the new options enabled is byte-for-byte identical to stock
egzumer v0.22 (commit `7607f0a`).

## What is tested and what is not

Everything below was done on **one** radio: a classic UV-K5 with bootloader 2.00.06.

**The two published 0.7.1 images were built but not flashed by us.** The 0.7.1 source was
run on the radio in a third profile (APRS receive, spectrum analyzer, normal PTT, no APRS
transmit). The A image differs from it by the APRS transmit code and by having no
spectrum analyzer; the F image by the FM radio and by having no APRS.

| Area | State |
|---|---|
| Main screen, status bar, menu, boot screen, spectrum analyzer display | Seen on the radio in the profile described above |
| PTT voice transmit | Works: heard on two other radios (tested on 0.6, same transmit code) |
| Roger beep (stutter) | In the image, not yet confirmed by ear |
| Entering and leaving APRS mode, restoring frequencies | Works on the radio |
| Serial stream, remote tuning, fast sweep | Worked on 0.4.1. Not re-tested on 0.7.1. Two known problems, see below |
| EEPROM safety | Calibration area identical to the backup after every flash |
| **APRS receive** | **Works on a bench, not yet off the air.** Test frames sent through a PMR446 handheld were decoded by the radio (9 of 10 in one tone polarity, about half in the other, strong clean signal). On the same radio the reference firmware K5-APRS decoded 2 real packets out of 16 detected, so weak signals are hard for this modem. Our firmware has not yet decoded a real station: local traffic is one mobile station every few hours |
| **APRS transmit** | **Never tried on the air.** Only checked on a computer: generated audio decoded by a test decoder. Needs a licensed operator to verify |
| Message editor, beacon and APRS settings screens | Not reviewed in detail |
| FM broadcast radio in the F image | Never run by us in any WDGWARS version |
| Long running stability, stack usage | Not measured |
| CHIRP | Not tested. The radio no longer reports itself as `EGZUMER`, so the egzumer CHIRP driver may refuse it |

Known problems:

- **No sound with the programming cable plugged in.** The cable plug disconnects the
  speaker and the microphone. The radio receives and transmits a carrier, but silently.
  Unplug the cable for normal use.
- **Spectrum analyzer, inherited from egzumer** With 128 steps the scan can touch one
  entry past the end of its buffer, and with 25, 50 and 100 kHz steps the filter setting
  is read from outside its table. Not fixed in this version.
- **Remote tuning with dual watch** When one VFO is a memory channel and dual watch is
  on, the tune command is sometimes refused with `K5,ERR,mode`.
- **Sweep after line noise** A sweep sent right after garbage bytes on the serial line
  is refused for a few seconds.
- **APRS and squelch 0** With squelch set to 0 the channel always looks busy and
  queued packets wait forever.
- **Long packets** Very long frames with a long preamble may be cut off (seen in
  simulation).

An independent code review of 0.4.1 found 38 issues. The critical ones in the new code
were fixed. Some issues in the inherited egzumer code were left as they are. The display
code added since then was checked with sanitizers on a computer, not reviewed again.

## Before you flash

1. **Back up your EEPROM**, including calibration. Use
   [k5prog](https://github.com/sq5bpf/k5prog) (see its readme for reading the whole
   EEPROM including calibration), or the egzumer web tool at
   <https://egzumer.github.io/uvtools/>. Keep the file somewhere safe.
2. **Keep a known good firmware** to go back to, for example the official
   [egzumer v0.22 release](https://github.com/egzumer/uv-k5-firmware-custom/releases/tag/v0.22).
3. Check the table in [Which radios this is for](#which-radios-this-is-for).

Flashing replaces the firmware only. It does not touch the EEPROM, so your channels,
settings and calibration stay. The APRS settings use the EEPROM block `0x1D00` to
`0x1D3F`. A full factory reset from the radio menu clears that block.

## How to flash

Put the radio in download mode: switch it off, hold **PTT**, switch it on. The screen
stays blank and the flashlight LED is on.

Each image comes in two formats. Use the right one for your tool:

| File | Use with |
|---|---|
| `*.packed.bin` | the egzumer web flasher <https://egzumer.github.io/uvtools/> (Chrome or Edge), the Quansheng PC programmer, and other tools that expect a "packed" firmware |
| `*.bin` (raw) | [k5prog](https://github.com/sq5bpf/k5prog): `k5prog -F -YYY -p /dev/ttyUSB0 -b wdgwars-0.7.1A-aprs-full.bin` |

Check the file against `SHA256SUMS.txt` before flashing.

Notes from our own flashing:

- k5prog sometimes hangs on the first attempt without writing anything. Stop it and run
  it again while the radio is still in download mode.
- On macOS k5prog needs a one line change to set the serial speed (`cfsetspeed` in
  place of `cfsetospeed`).

To go back, flash egzumer or the original Quansheng firmware the same way.

After flashing, set the menu item `POnMsg` to `FULL` if you want to see the boot screen.

## Building from source

You need `arm-none-eabi-gcc` (we used 13.3.1), `make`, and Python 3 with `crcmod` for
the packed files.

```sh
./build-all.sh 0.7.1
```

This builds both images into `release-bin/`. Every profile is compiled in its own clean
copy of the source tree. Do not switch profiles in one tree without `make clean`:
objects from another profile can end up in the image.

The exact options of each image are in `build-all.sh`. Other profiles that fit in flash:

- receive only: add `ENABLE_RX_ONLY=1` to either image
- APRS receive with the spectrum analyzer and normal PTT: the A options with
  `ENABLE_APRS_TX=0 ENABLE_SPECTRUM=1 ENABLE_HUD_SPECTRUM=1`

New build options (all default to 0, the stock egzumer options still work):

| Option | Effect |
|---|---|
| `ENABLE_WDG_FIXES` | the fixes to egzumer listed above |
| `ENABLE_WDG_ROGER` | the stutter roger beep |
| `ENABLE_HUD_MAIN`, `ENABLE_HUD_STATUS`, `ENABLE_HUD_MENU`, `ENABLE_HUD_APRS`, `ENABLE_HUD_SPECTRUM` | the new main screen, status bar, menu, APRS screens and spectrum analyzer display |
| `ENABLE_RSSI_PEAK`, `ENABLE_RSSI_HISTORY`, `ENABLE_APRS_ACTIVITY` | S-meter peak hold, RSSI history graph, APRS packet activity graph |
| `ENABLE_BOOT_LOGO` with `ENABLE_BOOT_PLAIN` | plain text boot screen |
| `ENABLE_UART_STREAM` | the serial protocol |
| `ENABLE_APRS_RX` | APRS mode. Forces the FM radio, VOX and DTMF calling off, and the spectrum analyzer off when APRS transmit is on |
| `ENABLE_APRS_TX` | APRS transmit. Needs `ENABLE_APRS_RX`. Ignored when `ENABLE_RX_ONLY=1` |
| `ENABLE_RX_ONLY` | blocks all transmitting and leaves the APRS transmit code out of the image |

The flash limit is 61 440 bytes. The linker fails if an image does not fit.

## Credits and licence

Apache License 2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE).

This firmware stands on other people's work:

- [DualTachyon](https://github.com/DualTachyon/uv-k5-firmware), the open
  reimplementation of the UV-K5 firmware
- [OneOfEleven](https://github.com/OneOfEleven/uv-k5-firmware-custom) and
  [egzumer](https://github.com/egzumer/uv-k5-firmware-custom), whose v0.22 is the base
  of this fork. The original egzumer readme is kept as
  [README-egzumer.md](README-egzumer.md)
- [fagci](https://github.com/fagci/uv-k5-firmware-fagci-mod), the spectrum analyzer
- [K5-APRS by Andy Smith (VE6LY)](https://github.com/nsnw/uv-k5-aprs), from which the
  APRS receive method, the AX.25 code and the packet transmitter are derived
- [sq5bpf](https://github.com/sq5bpf/k5prog), k5prog and the protocol research

WDGWARS changes are by LOCOSP.
