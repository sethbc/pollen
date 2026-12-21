# pollen
16-step groovebox firmware for the Daisy Seed3 Desktop DevKit.

Pollen is a 5-track step sequencer (kick, snare, hi-hat, percussion, mono bass)
built on [libDaisy](https://github.com/daisyaudio/libDaisy) and
[DaisySP](https://github.com/daisyaudio/DaisySP), which are included as git
submodules under `lib/`.

## Status

Milestone 6, the end of the v1 plan: five tracks (kick, snare, hi-hat,
percussion, bass) with swing, accents and bass notes per step, 16 pattern
slots on the SD card, sync by MIDI clock or gate, and the bass line on MIDI
and CV/gate out. See [docs/sync.md](docs/sync.md) and
[docs/controls.md](docs/controls.md) for how to play it.

The hardware test firmware from milestone 1 lives in `tools/bringup`. See
[docs/bring-up.md](docs/bring-up.md) to build, flash and test the kit with it.

## Quick start

```sh
git clone --recursive https://github.com/sethbc/pollen
cd pollen
make libs && make   # builds build/pollen.bin
make test           # runs the host unit tests
```

Flash `build/pollen.bin` the same way as the bring-up firmware, with
`make program-dfu` from the repo root.

## License

Pollen is licensed under the [MIT + No Claude License (MITNC-1.0)](LICENSE). Third-party code such as libDaisy and DaisySP keeps its own MIT license.
