# js8call.jsc - the JSC word list of JS8Call for the radio

The words that JS8 free text is packed with: 51,667 words in 808 blocks of 64, arithmetic coded with the letter model of
the app (`js8lib/js8_dictab.h`), and 134 less common words that hams use with their numbers. Put it in **disk0, root
folder, named `js8call.jsc`** with the CEC RT-950 Manager (Disk0 page). JS8CALL and JS8CALL+KBD read it; without it they
still receive and send calls, commands, heartbeats, grid squares, signal reports and spelled-out text, and show `~` for
words of the list.

Made by `../tools/mkdict.py` from `JS8_JSC` of the JS8Call source and its user guide:

    python -I tools/mkdict.py <JS8Call source> <JS8Call source>/docs/user_guide/JS8Call_User_Guide.md

Licence: GPL-3.0 (LICENSE in this folder), because the list comes from JS8Call, (C) 2018 Jordan Sherer and the JS8Call
authors. Its source is the JS8Call source code plus `tools/mkdict.py`.

Format (little endian): "JSD2", u32 words (51667), u32 supplement count, u32 supplement offset; the block index
(809 x u24 offsets); the blocks; the supplement: u32 (number | length << 18) each, then their letters.
