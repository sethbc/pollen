# Controls (milestone 2)

Milestone 2 has one track, the kick. At power-up the pattern is four on the
floor (steps 1, 5, 9 and 13) and the sequencer is stopped.

| Control | What it does |
| --- | --- |
| SW18 up | **Step mode.** Buttons 1-16 turn steps on and off. |
| SW18 center or down | **Track mode.** Button 9 mutes the kick, button 16 is play/stop. |
| Pot 1 | Kick tune, 30-90 Hz |
| Pot 2 | Kick decay |
| Pot 3 | Kick tone |
| Pot 4 | Kick level |
| Pot 8 | Tempo, 60-200 BPM |
| Line in | Passes straight through to the outputs, mixed with the kick |

## LEDs

- **Step mode:** a dim LED is a step that's on. The bright LED is the
  playhead. Over an empty step the playhead shows faintly.
- **Track mode:** LED 1 shows the selected track (the kick). LED 9 is lit
  while the kick is muted. LED 16 is lit while playing.
- **Seed LED:** flashes on each beat while playing.

## Serial monitor

Once a second the firmware prints average and peak CPU load and the tempo
over the kit's USB port.

## Untested assumptions

These come from the libDaisy driver, not from the hardware, and need checking
on the kit:

- Which physical pot is pot 1 and which is pot 8.
- That "up" on SW18 is the position the driver reports as `POS_UP`.
- That button N lines up with LED N.
