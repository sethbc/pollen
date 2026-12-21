# Controls (milestone 6)

Pollen has five tracks: kick, snare, hi-hat, percussion and bass. At power-up
a demo pattern is loaded and the sequencer is stopped.

## Modes

| SW18 | Mode | Buttons |
| --- | --- | --- |
| Up | **Step mode** | Buttons 1-16 edit the selected track's steps (see below) |
| Center | **Track mode** | 1-5 select a track, 9-13 mute a track, 16 is play/stop |
| Down | **Pattern mode** | 1-16 are pattern slots on the SD card (see below) |

## Editing steps

In step mode a step changes when you release its button.

- **SW17 down:** a press turns the step on or off.
- **SW17 up (accent entry):** a press toggles the step's accent. Accenting an
  off step turns it on. Accented hits are louder and brighter.
- **Bass notes:** on the bass track, hold a step and turn pot 1 to set its
  note, from the root up two octaves. The step turns on and isn't toggled
  when you let go. Pot 1 goes back to the bass root once you turn it again.

## Pattern slots

In pattern mode (SW18 down) each button is a slot. A slot holds every
track's steps (on, accent, bass note) and each track's sound (pots 1-4).

- **Load:** tap a slot. The pattern changes at the next audio block, and
  playback keeps going.
- **Save:** hold a slot. After a moment its LED blinks; keep holding for a
  second and the playing pattern is saved there.
- **LEDs:** the current slot is bright, saved slots are dim, and empty slots
  are off. All LEDs blinking means the SD card could not be read or written.

Slots are files named `POLLEN01.PAT` to `POLLEN16.PAT` in the root of a
FAT-formatted card. Saving or loading can briefly delay MIDI clock out.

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
| 7 | Swing, from straight to 75% (0.66 is a triplet feel) |
| 8 | Tempo, 60-200 BPM (internal clock only) |

Line in passes straight through to the outputs, mixed with Pollen.

For MIDI, gate and CV jacks, see [sync.md](sync.md).

## LEDs

- **Step mode:** dim LEDs are the selected track's steps, and accented steps
  are brighter. The brightest LED is the playhead. Over an empty step the
  playhead shows faintly.
- **Track mode:** LEDs 1-5 show the tracks, with the selected one bright and
  muted ones off. LEDs 9-13 are lit for muted tracks. LED 16 is lit while
  playing.
- **Pattern mode:** see Pattern slots above.
- **Seed LED:** flashes on each beat while playing.

## Serial monitor

Once a second the firmware prints average and peak CPU load, the tempo,
the swing and the clock source over the kit's USB port.

## Output

A limiter on each output channel keeps the mix from clipping.

## Untested assumptions

These come from the libDaisy driver, not from the hardware, and need checking
on the kit:

- Which physical pot is pot 1 and which is pot 8.
- That "up" on SW18 is the position the driver reports as `POS_UP`, and that
  "up" on SW17 reads as pressed.
- That button N lines up with LED N.
- That the SD card works at the standard 25 MHz speed.
- CPU load with all five voices. If peak load is over about 70%, tell me and
  I'll trim the bass filter.
