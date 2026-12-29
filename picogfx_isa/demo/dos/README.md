# Quake on the PicoGFX, on real DOS

The same `PGQUAKE.EXE` as in DOSBox-X, on a PC that was started from a DOS stick. It uses the card directly, through the ISA8888.
This needs firmware v0.24 or v0.25 on the Pico Plus 2 and build 12 on the PicoGUS.

In Windows, with the stick in and its letter in place of `E:`:

    .\copy_to_stick.bat E:

It takes `it8dos.exe`, and Quake if the stick has none, from the ISA8888 repository next to this one.
Then switch the PC off at the wall for 30 seconds, start it from the stick and type:

| Command | What it does |
|---|---|
| `pgqtest` | the whole test, then Quake to play |
| `pgqtest nogame` | the test alone |
| `pgqtest play` | only Quake; `pgqtest play +map e1m1` starts in a level |

1. **Pictures.** `PGCHECK` plays demo1 and compares 38 of the card's pictures with those of Quake's own renderer. It passes if
   at least 90 percent of the pixels are nearly the same. 97.4 percent were in DOSBox-X on the card. The pictures are in `QSAVE`.
2. **Speed.** `timedemo demo1` and `timedemo demo3`. In DOSBox-X on the card demo1 had 47.5 (v0.24), and demo3 46.1 (v0.23.1).
3. **Playing**, with the keyboard, and with a mouse if a DOS mouse driver is loaded. There is no sound, because the PicoGUS is the PicoGFX.

The report is `PGQTEST.TXT`. `RESULT: PASS` is about the pictures and that nothing stopped, not about the speed.
Do not load `pg8888` or `gus8888` before it: they use the ISA8888 too.

By hand: `pgquake -port 86A0 -basedir QUAKE -save QSAVE -nosound`. With `-port` each access to the card is timed by itself, with interrupts off. One of 20 ms or
more ends the program, and nothing touches the card any more. `-bench +timedemo demo1` leaves by itself and writes the result
into `QSAVE\PGQUAKE.TXT`. Its source is in `quake/`.
