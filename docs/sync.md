# Sync, MIDI and CV (milestone 5)

## Clock sources

Pollen picks its clock automatically, in this order:

1. **MIDI clock** at the MIDI in jack, while clock messages keep arriving
   (within 0.5 s). It runs at 24 pulses per quarter note and keeps
   Pollen's swing.
2. **Gate clock** at gate in 1, while pulses keep arriving (within 2 s).
   Each rising edge is one step (16th note), so swing does not apply. Use
   pulses at least 2 ms long.
3. **Internal clock** from the tempo pot.

With an external clock, the tempo pot does nothing, and the serial monitor
shows which source is in use.

## Transport

- **MIDI start or continue** starts Pollen from step 1, on the next clock
  pulse. **MIDI stop** stops it. Continue does not resume mid-bar.
- **Button 16** in track mode still starts and stops Pollen on any clock.
  On an external clock, playback begins on the next pulse.
- **Gate in 2** resets: the next step played is step 1.

## MIDI out

- **Clock:** on the internal clock, Pollen sends 24 PPQN clock at the
  straight (unswung) tempo. On MIDI clock, incoming clock passes through.
  On gate clock, no MIDI clock is sent.
- **Start and stop:** sent whenever Pollen starts or stops.
- **Bass line:** the bass track plays on MIDI channel 1. Notes last until
  the next step, with velocity 100, or 127 for an accent. Muted or empty
  steps send nothing.

Other incoming MIDI (notes, CCs) is ignored for now.

## CV and gate

| Jack | Use |
| --- | --- |
| CV out 1 | Bass pitch, 1 V/oct, C1 = 0 V |
| CV out 2 | Bass gate, high for half a step |
| CV in 1 | Adds to the bass filter cutoff |
| CV in 2 | Transposes the bass up to an octave either way |

**CV ranges are not verified.** The code assumes the DAC gives 0 to 5 V
across its range (`kDacMaxVolts` in `src/main.cpp`) and that the CV ins
read -1 to 1 across their full range. Measure CV out 1 with a meter: at
power-up both outs are 0 V. Then play a C3 bass note, which should read 2 V. Report what you see and
I'll calibrate.
