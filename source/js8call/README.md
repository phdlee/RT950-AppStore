# JS8CALL

JS8 for the RT-950 Pro: compatible with the JS8Call program (keyboard to keyboard text, heartbeats, directed commands). Receives
on the Si4732 (USB) below 30 MHz and on the BK4829 above, transmits by moving the carrier (no FM audio).

**Licence: GPL-3.0** (LICENSE). The message formats, code tables and the word list come from JS8Call, (C) 2018 Jordan Sherer
KN4CRD and others. Give the source with the package when you pass it on.

**Install:** the package, and the word list `data/js8call.jsc` (68 KB, GPL-3.0, `data/README.md`) in disk0 (Manager > Disk0, root
folder). The list is a separate file so that the package stays small (44 KB / 56 KB in the app pool); without it the app
works, but free text shows `~` for most words. JS8CALL+KBD and the CEC Keyboard also read `kbdwords.bin` (`../engkbd/data`).

| | NORMAL | FAST | TURBO | SLOW |
|---|---|---|---|---|
| symbol / slot | 160 ms / 15 s | 100 ms / 10 s | 50 ms / 6 s | 320 ms / 30 s |
| receive, 50 % of the frames (white noise, 2500 Hz) | -18.7 dB | -16.7 dB | -13.5 dB | no: twice the FFT memory |
| transmit | yes, 17 m and up | no | no | no |

NORMAL has the tones and timing of FT8 (79 x 160 ms, 6.25 Hz), so the Dock's FT8 transmitter sends it from its 1 ms interrupt.
The shorter symbols need a timer an app does not have; the Dock would need a `tx_start` with a symbol length.

## Parts
- `js8lib/js8_rx.c` - receive engine: 9600 Hz audio in, 36 frames followed at once in 23 KB, no slot clock needed, works in steps of
  a quarter symbol. `js8rx_focus` keeps eight followers for the partner and decodes that station first.
- `js8lib/js8_code.c` - LDPC (174,87) + CRC-12. `js8_msg.c` - frames <-> text. `js8_dict.c` - the JSC word list, arithmetic coded in
  the disk0 file `data/js8call.jsc` (68 KB, read in pieces): the first 51667 numbers, without letter groups that split no English word (`tools/unused.txt`).
- `talk.c` - frames -> messages, stations. `main.c` - receiver, slots, transmission, screens. `kbd.c` - version with keyboard only.

RAM: the 30 KB app window (`ram30k.ld`), no 224 KB mode. Audio: the app works on the block that the ADC filled last, so nothing may
take longer than 200 ms: the screen is painted 16 rows per tick. The log line at the end shows lost blocks.

## Two versions
| | JS8CALL | JS8CALL+KBD |
|---|---|---|
| build | `make` -> `build/js8call.cpk` | `make WITH_KBD=1` -> `build_kbd/js8call_kbd.cpk` |
| pool | 44 KB | 56 KB |
| keyboard | the radio's own (64 characters) or any installed one | CEC Keyboard inside (`../engkbd/main.c`), or the radio's: SETUP > Keyboard |
| while typing | no receiving: the Dock stops an app's tick while its keyboard is open | receiving and sending go on |

`make both` builds the two. They are separate packages (own name, settings and phrases); `package_kbd.json` is made from `package.json` by
`tools/mkvariant.py`, so change only `package.json`.

## Build and test
PC tools (gcc, Python with numpy), all in `host/`:
- `js8sim` decode rate in noise; `js8dec` raw audio -> frames; `js8msg` + `js8ref.py` cross-check of the messages with an independent
  copy of JS8Call's packing; `js8wav` makes a band from `host/scenes/*.txt` as WAV.
- `make waves` writes the WAV files of the tests, then `test.json` (contact, phrase, free text, transmission) and `test_auto.json` (AUTO, phrase
  editing, FAST, TURBO, log), `test_2m.json` (no GPS, 2 m, the Dock's keyboard), `test_kbd.json` (version with keyboard: decodes while typing) with `sdk/tools/docktest.py`. `host/js8air.py` decodes what `tx_air_audio` recorded. The emulator's model of
  REG_3B is five times too small for the tone steps: use a private build with 192.3077e-9 in `board.c` for that check only.

`python -I tools/mkdict.py <JS8Call source> <its user guide .md>` makes the word list again.
