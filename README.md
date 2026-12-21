# pollen
16-step groovebox firmware for the Daisy Seed3 Desktop DevKit.

Pollen is a 5-track step sequencer (kick, snare, hi-hat, percussion, mono bass)
built on [libDaisy](https://github.com/daisyaudio/libDaisy) and
[DaisySP](https://github.com/daisyaudio/DaisySP), which are included as git
submodules under `lib/`.

## Status

Milestone 1, bring-up: the firmware is the Desktop DevKit UI Template, used to
check the kit. See [docs/bring-up.md](docs/bring-up.md) to build, flash and test it.

## Quick start

```sh
git clone --recursive https://github.com/sethbc/pollen
cd pollen
make libs && make
```

## License

Pollen is licensed under the [MIT + No Claude License (MITNC-1.0)](LICENSE). Third-party code such as libDaisy and DaisySP keeps its own MIT license.
