# Milestone 1: bring-up

The bring-up firmware in `tools/bringup` is the libDaisy Desktop DevKit UI
Template, built from this repo.
It checks that the kit, the toolchain and the flashing setup all work before the
groovebox code goes in.

## Build

You need the Daisy toolchain (`arm-none-eabi-gcc`, `make`, `dfu-util`). See the
[toolchain install guides](https://docs.daisy.audio/) for macOS.

```sh
git clone --recursive https://github.com/sethbc/pollen
cd pollen
make libs      # builds libDaisy and DaisySP, once
make bringup   # builds tools/bringup/build/pollen-bringup.bin
```

If you cloned without `--recursive`, run
`git submodule update --init --recursive` first.

## Flash

The kit is powered from its own USB-C port, so Pollen uses the bootloader
variant that takes firmware over that port.

1. **Install the bootloader, once.** Connect the Seed3's own USB-C port, hold
   BOOT, tap RESET, release BOOT, then run `make program-boot`. Or pick the
   "v6.x (external)" bootloader at [flash.daisy.audio](https://flash.daisy.audio/).
2. **Flash Pollen.** Connect the kit's USB-C port (above the Seed3). Press
   RESET, then BOOT. The Seed's USR LED blinks quickly, then pulses slowly.
   Run `make -C tools/bringup program-dfu`, or upload
   `tools/bringup/build/pollen-bringup.bin` at
   [flash.daisy.audio](https://flash.daisy.audio/).

You only need step 1 again if you change bootloader variants.

## Test checklist

Open a serial monitor on the kit's USB port (for example
`screen /dev/tty.usbmodem* 115200`). Each input prints a line when it changes.

- [ ] The Seed's USR LED blinks at a steady rate.
- [ ] Each of the 16 buttons lights its LED and prints a line.
- [ ] Each of the 8 pots prints its value when turned.
- [ ] SW17 (2-way) and SW18 (3-way) print their positions.
- [ ] Gate in 1 and 2 print "Trig!" on a rising gate.
- [ ] CV in 1 and 2 print their values when changed.
- [ ] CV out 1 ramps up and CV out 2 ramps down, about 2.5 s per cycle.
- [ ] Audio at the line inputs comes out of the line outs and headphones.
- [ ] Plugging in the L and R inputs and the SD card prints a line each.
- [ ] MIDI note-on messages at MIDI in come out of MIDI out.

Note anything that fails, and what voltages you measure on the CV outs at the
ends of the ramp if you have a meter. Those set the CV ranges for milestone 5.
