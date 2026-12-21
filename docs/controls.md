# Controls (milestone 3)

Pollen has five tracks: kick, snare, hi-hat, percussion and bass. At power-up
a demo pattern is loaded and the sequencer is stopped.

## Modes

| SW18 | Mode | Buttons |
| --- | --- | --- |
| Up | **Step mode** | Buttons 1-16 turn steps of the selected track on and off |
| Center or down | **Track mode** | 1-5 select a track, 9-13 mute a track, 16 is play/stop |

## Pots

Pots 1-4 control the selected track. After you change track, a pot only
takes over once you turn it, so switching tracks never changes a sound by
itself.

| Track | Pot 1 | Pot 2 | Pot 3 | Pot 4 |
| --- | --- | --- | --- | --- |
| 1 Kick | Tune (30-90 Hz) | Decay | Tone | Level |
| 2 Snare | Tune (100-400 Hz) | Decay | Snappy | Level |
| 3 Hi-hat | Tune (2-8 kHz) | Decay | Tone | Level |
| 4 Percussion | Pitch (100-1600 Hz) | Decay | Brightness | Level |
| 5 Bass | Note (C1-C3) | Decay | Filter envelope amount | Level |

| Pot | Always controls |
| --- | --- |
| 5 | Bass filter cutoff |
| 6 | Bass filter resonance |
| 7 | Unused (swing in milestone 4) |
| 8 | Tempo, 60-200 BPM |

Line in passes straight through to the outputs, mixed with Pollen.

## LEDs

- **Step mode:** dim LEDs are the selected track's steps. The bright LED is
  the playhead. Over an empty step the playhead shows faintly.
- **Track mode:** LEDs 1-5 show the tracks, with the selected one bright and
  muted ones off. LEDs 9-13 are lit for muted tracks. LED 16 is lit while
  playing.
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
- CPU load with all five voices. If peak load is over about 70%, tell me and
  I'll trim the bass filter.
