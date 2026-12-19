# RF Hack in five minutes

*For version 2.4. The decoders DMR, D-STAR, YSF and P25 need 2.4 on a newer Dock: 2.3 ends with "error -2".*

## Start a decoder

1. Open **RF Hack**. You see a grid of signals.
   **Green** = text, pictures or call signs come out. **Amber** = found and measured only. **Cyan** = only information, no decoder.
2. Move with the **arrows** or the **dial**, for example to **POCSAG**.
3. Press **MENU**. The decoder runs at once: there is no extra start key.
4. Press **MENU** again for the usual frequencies: UP / DOWN pick, MENU tunes.
   Or type one: `1 4 4 8 0 0` = 144.800 MHz, then MENU.
5. Top right: **HUNT** = nothing recognised yet, **SYNC** = a signal of this kind is being read.
6. **EXIT** or **\*** goes back to the grid, EXIT there ends the app.

## Keys in a decoder

| key | does |
|---|---|
| UP / DOWN, dial | tune one step |
| LEFT / RIGHT | older / newer lines |
| A/B | FM, AM, DSB, CW (or AM / USB on short wave) |
| # | the other receiver (below 30 MHz) |
| MENU | usual frequencies |

## Nothing appears?

* Is there a signal at all? The curve below the frequency must move.
* The right demodulator: pagers, SAME, DMR = **FM**; ACARS = **AM**; weather fax, RTTY, PSK31 = **USB**.
* Pagers and ACARS are local: look for the frequencies of your own country. Many countries have no POCSAG any more.
* Receiving other people's messages may be restricted where you live: check your local rules.
* Short wave USB needs the SSB patch (the Manager installs it when it connects) and a real antenna, not the short whip.

## Weather fax

1. Open **WEFAX**, press **MENU**: 50 frequencies with their stations. The list already allows for USB (1.9 kHz below the published frequency).
2. The stations send by a timetable; between the pictures there is silence or a steady tone.
3. The picture leans: **LEFT / RIGHT** until its edge is straight. The radio remembers this.
4. The white margin is in the middle of the picture: **V/M** shifts it.
