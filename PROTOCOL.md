# WDGWARS serial protocol

Present in images built with `ENABLE_UART_STREAM=1` (all release images). It lets a
computer read the receiver and tune it. **There is no command that transmits and no new
command that writes to the EEPROM.**

`tools/k5host.py` is a small reference client.

## Transport

The standard programming cable, 38400 baud, 8N1.

Commands from the computer use the stock Quansheng framing:

```
AB CD <len u16 LE> <obfuscated: payload + CRC16> DC BA
payload = <command id u16 LE> <data size u16 LE> <data>
```

- CRC is CRC-16/XMODEM over the payload, stored low byte first.
- Payload and CRC are XORed with the repeating 16 byte key
  `16 6c 14 e6 2e 91 0d 40 21 35 d5 40 13 03 e9 80`.
- `len` is the length of the payload without the CRC.

Replies to the new commands are plain ASCII lines, each starting with `K5,` and ending
with `\n`. Stock commands still reply with stock binary frames, so a client should scan
the incoming bytes for `K5,` and ignore the rest.

All frequencies are unsigned integers in units of **10 Hz** (145.500 MHz = `14550000`).

## Identifying the radio

Stock command `0x0514` (hello, data = any u32 timestamp). The version string in the
reply starts with `WDGWARS`, for example `WDGWARS 0.4.1A` (`A` = APRS image, `F` = FM
image).

Note: after `0x0514`, and after any stock EEPROM read or write, the radio treats the
link as a programming session for about 6 seconds. During that time `0x0702` and
`0x0704` answer `K5,ERR,busy`.

## 0x0701 stream

Data: `<mask u8> <period u16 LE, milliseconds>`

| Mask bit | Lines it enables |
|---|---|
| 1 | `K5,RSSI,<freq>,<dbm>,<noise>` every period |
| 2 | `K5,SQL,<freq>,<dbm>,<open 0/1>,<code>` when the squelch opens or closes. `code` is the CTCSS tone in 0.1 Hz, `Dnnn` for DCS, or `-` |
| 8 | `K5,STATE,<busy/idle>,<mode>` when it changes. Mode is one of `vfo`, `mr`, `scan`, `menu`, `fm`, `spec`, `aprs` |

Reply: `K5,OK,<mask>,<period in ms>`. The period is rounded to 10 ms and is never
shorter than 50 ms. Period 0 means 100 ms. Mask 0 stops the stream and gives the
receiver back if it was tuned remotely.

`noise` is the raw noise indicator of the RF chip (0 to 127). No RSSI lines are sent
while the radio transmits, sleeps in power save, or is in FM broadcast or spectrum mode.

## 0x0702 tune

Data: `<freq u32 LE> <modulation u8: 0 FM, 1 AM, 2 USB> <bandwidth u8: 0 wide, 1 narrow>`

Tunes the receiver without touching the stored VFO or the EEPROM. The screen shows the
remote frequency. Pressing a key on the radio, or stopping the stream with mask 0, gives
the receiver back to the user.

Replies: `K5,TUNE,<freq>` or `K5,ERR,<reason>`.

## 0x0704 sweep

Data: `<start u32 LE> <step u32 LE> <points u8, 1..64> <modulation u8> <bandwidth u8>`

Measures signal strength on `points` frequencies starting at `start`, then restores the
receiver. Takes about 13 ms per point (64 points in roughly 860 ms).

Reply: `K5,SWEEP,<start>,<step>,<points>,<hex>` where `hex` has two hex digits per
point. The value is the raw RSSI divided by 2: `dBm = value - 160`. `00` means no
reading (the receiver did not settle in time).

## 0x0703 APRS mode (A images only)

Data: `<on u8: 1 or 0>`

Turns the APRS mode on or off, as `F` + `0` does on the keypad. Reply: `K5,OK,aprs,1`
or `K5,OK,aprs,0`.

Every decoded packet is sent as `K5,APRS,<packet in TNC2 text format>`. Callsign
characters other than letters and digits are replaced with `?`, so a packet cannot inject
a fake line. A session started from the cable can never transmit, even in the full image.
In the full image, packets the radio itself sent from the keypad are reported as
`K5,APRSTX,<TNC2>`.

While APRS mode is active, tune and sweep answer `K5,ERR,mode`.

## Errors

| Reply | Meaning |
|---|---|
| `K5,ERR,range` | bad parameter: frequency out of the receive range, unknown modulation, more than 64 points, zero step |
| `K5,ERR,busy` | the radio is transmitting, a key is being used, a programming session is active, or a save is pending. Try again |
| `K5,ERR,mode` | wrong mode for this command: a menu or another screen is open, the active VFO is a memory channel (tune only), or APRS mode is on |

Frames with a bad CRC are ignored without a reply.

## Known problems

- With dual watch on and one VFO set to a memory channel, tune is refused with
  `K5,ERR,mode` whenever the radio happens to listen to the memory channel. Retry, or
  turn dual watch off.
- A sweep sent right after garbage on the line is refused for a few seconds.
