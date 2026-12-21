# WDGWARS firmware for the Quansheng UV-K5

![WDGWARS on a Quansheng UV-K5, illustration](images/wdgwars-hero.jpg)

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

![Main screen, rendered by the host simulator](images/wdgwars-main.png)

*All screenshots in this file are simulator renders with example data, not photos of a radio.*

## Which radios this is for

This firmware is for radios built around the **DP32G030** microcontroller and the
**BK4819** RF chip, with a bootloader that accepts egzumer firmware:

| Radio | Works with this firmware |
|---|--- |
| Quansheng UV-K5 (classic, original hardware) | Yes. This is the only model it was run on (bootloader 2.00.06) |
| Quansheng UV-K5(8), UV-K6, UV-5R Plus | Expected to work, same as egzumer v0.22. Not tested by us |
| Quansheng UV-K5 V3, UV-K1 and other newer revisions with a different MCU | **No. Do not flash.** Different processor, the radio will not start |
| Any other brand or model | No |

If egzumer v0.22 runs on your radio, this firmware is built for the same hardware. If you
are not sure which revision you have, do not flash it.

![Illustration of the radio running WDGWARS](images/wdgwars-radio.jpg)

*An illustration of the radio, not a photo. The picture on its screen is a real render of
this firmware (memory channels shown by name). The key layout is the one of the
UV-K5(8) / UV-K6 body; the classic UV-K5 has the same keys in a slightly different
case.*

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
|---|---|---|---|---|--- |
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

### Main screen

![Main screen: idle, receiving, transmitting](images/wdgwars-main.png)

*Left to right: idle, receiving on VFO A, transmitting on VFO A.*

The screen has two fixed sections and a row between them.

- **VFO A is always the top section, VFO B always the bottom one.** Nothing from one
  section is ever drawn in the other.
- **Header bar** Each section starts with a black bar with inverted text: the VFO
  letter, then `F1`..`F7` (frequency band) or `M001`..`M200` (memory channel), then
  `RX` or `TX` while it is active, then the power level (`L`, `M`, `H`). The **long**
  bar is the VFO you are operating; the short one is the other VFO. The arrow after the
  letter marks the VFO that transmits when you press PTT.
- **To the right of the bar** modulation (`FM`, `AM`, `USB`), bandwidth (`W` wide, `N`
  narrow) and, on the next line, the CTCSS tone or DCS code. Flags follow when set:
  `+`/`-` repeater offset, `R` reverse, `C` compander, `S` scrambler.
- **Main value** in large type: the frequency, or the channel name or number, see
  [Channel names](#channel-names).
- **Middle row** `SQL n` and the squelch position when idle; signal level in dBm, the
  S value and a slanted S-meter while receiving; `MIC` and the microphone level while
  transmitting. Messages such as a DTMF string being typed also appear here.
- **Status bar** (top line): `R` with small signal bars while receiving, `T` while
  transmitting, `DWR` for dual watch, `S` while scanning, `LINK` when a computer is
  using the serial protocol, the key lock and `F` indicators, battery percentage or
  voltage and the battery icon.

![Main screen: other states](images/wdgwars-states.png)

*Top row: typing a frequency, dual watch receiving on B, frequency scan. Bottom row:
`BUSY` and `TX DISABLE` messages, typing a DTMF string, RSSI history graph (F image).*

#### Keys on the main screen

These are the egzumer keys. A long press of a digit does the same as `F` followed by
that digit.

| Key | Short press | After `F` (or long press) |
|---|---|--- |
| `0`..`9` | type a frequency (VFO mode) or a channel number (memory mode) | see the rows below |
| `1` | | next frequency band (VFO mode) |
| `2` | | switch between VFO A and VFO B |
| `3` | | switch between VFO mode and memory channels |
| `4` | | copy the frequency of a nearby transmitter (frequency counter) |
| `5` | | **F image:** spectrum analyzer. **A image:** no function |
| `6` | | cycle transmit power: low, mid, high |
| `7` | | add the channel to scan list 1, 2, both or none |
| `8` | | reverse (swap receive and transmit frequency) |
| `9` | | jump to the "one call" channel |
| `0` | | **A image:** APRS mode. **F image:** FM broadcast radio |
| `UP` / `DOWN` | next or previous frequency step or channel; hold to repeat | |
| `*` | start typing a DTMF string; **long press:** start or stop scanning | scan for the CTCSS/DCS code of the received signal |
| `F` (`#`) | arm the second function; **long press:** key lock on or off | |
| `MENU` | open the menu; **long press:** the function set in menu item `M Long` | |
| `EXIT` | cancel input, stop scanning | |
| `PTT` | transmit | |
| side key 1, side key 2 | the functions set in menu items `F1Shrt`, `F1Long`, `F2Shrt`, `F2Long` (flashlight, monitor, power, scan and others) | |

### Channel names

![Channel display modes](images/wdgwars-names.png)

*Left to right: `NAME+FREQ`, `NAME`, `CHANNEL`.*

Memory channels programmed with names (for example in CHIRP) are shown according to the
menu item `ChDisp`, the same setting as in egzumer:

| `ChDisp` | Main value of a memory channel |
|---|--- |
| `FREQ` | the frequency |
| `CHANNEL` | `CH-001` |
| `NAME` | the name in large type (up to 10 characters) |
| `NAME+FREQ` | the name in large type and the frequency in small type on the right |

A channel without a name shows its frequency. The header bar always shows the memory
number, and the `I` / `II` marks show membership of scan lists 1 and 2.

### Menu

![Menu: browsing and editing](images/wdgwars-menu.png)

*Left: browsing, the current value is visible before you enter editing. Right: editing.*

The menu items are those of egzumer, plus `APRSid` in the A image.

| Key | Action |
|---|--- |
| `MENU` | open the menu; enter editing of the selected item; confirm the new value |
| `UP` / `DOWN` | previous or next item; while editing, change the value |
| `0`..`9` | jump to an item by its number |
| `EXIT` | cancel editing; leave the menu |

Items worth knowing in this firmware:

| Item | What it does here |
|---|--- |
| `ChDisp` | how memory channels are shown, see above |
| `POnMsg` | `FULL` shows the boot screen, `MESSAGE` the welcome text from the EEPROM, `VOLTAGE` the battery voltage, `NONE` nothing |
| `Roger` | `ROGER` sends the stutter beep at the end of each transmission, `MDC` the egzumer MDC burst, `OFF` nothing |
| `APRSid` | (A image) your callsign for APRS |
| `F1Shrt`, `F1Long`, `F2Shrt`, `F2Long`, `M Long` | functions of the side keys and of a long press of `MENU` |
| `F Lock` | which bands may transmit |

### Spectrum analyzer (F image)

![Spectrum analyzer](images/wdgwars-spectrum.png)

*Top row: several signals, cursor on a peak with a 1 kHz step. Bottom row: 16 steps,
typing a frequency.*

Press `F` then `5`. The analyzer is fagci's, as included in egzumer; only its display
was redrawn. Scanning, measuring and keys are unchanged.

- **Top line** the range of the dBm scale and the battery.
- **Second line** number of steps × step size, modulation and listen bandwidth, and the
  squelch trigger level (`T-88`) on a black plate.
- **Large line** the frequency of the strongest signal and its level in dBm.
- **Graph** light segmented bars on a dark panel. The dashed line is the trigger level:
  a signal above it opens the speaker.
- **Bottom line** start frequency, span (`±800.00k`) and end frequency.

| Key | Action |
|---|--- |
| `1` / `7` | scan step larger / smaller |
| `2` / `8` | frequency shift step larger / smaller |
| `3` / `9` | top of the dBm scale up / down |
| `4` | number of steps: 16, 32, 64, 128 |
| `5` | type the centre frequency |
| `6` | listen bandwidth |
| `0` | modulation: FM, AM, USB |
| `UP` / `DOWN` | shift the scanned range up / down |
| `*` / `F` | trigger level up / down |
| side key 1 | exclude the current peak frequency from the scan (blacklist) |
| side key 2 | backlight on or off |
| `PTT` | lock onto the peak and open the single frequency view |
| `EXIT` | leave the analyzer |

![Single frequency view and receiver parameters](images/wdgwars-still.png)

*Left: single frequency view. Right: receiver parameters, `LNA` selected.*

The single frequency view listens on one frequency and shows its level as a bar.

| Key | Action |
|---|--- |
| `UP` / `DOWN` | frequency up / down; with a parameter selected, change its value |
| `MENU` | select the next receiver parameter: `LNAs`, `LNA`, `PGA` (gain stages), `IF` |
| `3` / `9`, `*` / `F`, `0`, `5`, `6` | as in the analyzer |
| side key 1 | monitor (speaker always open) on or off |
| side key 2 | backlight on or off |
| `EXIT` | close the parameter selection; back to the analyzer |

The analyzer does not transmit. Its settings are not saved when you leave it.

### FM broadcast radio (F image)

Press `F` then `0`. This is the egzumer FM receiver, unchanged and with the stock
display; see the [egzumer readme](README-egzumer.md) for its keys.

### Boot screen and roger beep

- **Boot screen** Plain text on a dark background: `WDGWars`, `H4M`, `by LOCOSP`. It is
  shown only when the menu item `POnMsg` is set to `FULL`.
- **Roger beep** With `Roger` set to `ROGER`, releasing PTT sends a short stuttering
  sequence: six fast high/low tone pairs, a pause, three more pairs and a low tail,
  about 0.3 s in total. It is transmitted, so you hear it on the receiving radio, not on
  your own.

All drawing is done in code. There are no bitmaps, because the radio has only 60 KB of
flash.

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

![APRS screens](images/wdgwars-aprs.png)

*Top row: listening with no stations yet, station list. Bottom row: packet details,
inbox.*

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
|---|--- |
| `UP` / `DOWN` | select a station or message, scroll text |
| `MENU` | open or close details (raw packet, or message text) |
| `*` | switch between the station list and the inbox |
| `EXIT` | go back one level, leave the mode from the station list |
| `1` | write a message to the selected station |
| `2`, then `MENU` | send a beacon now |
| `F`, then `#` | APRS settings |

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
|---|--- |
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
|---|--- |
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
|---|--- |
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
