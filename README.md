# ANTHEM

**One supersaw voice with the whole M-VAVE FM-1 behind it.**

ANTHEM is a monophonic lead for trance and anything that wants a wall of saws. Four layers of free-running saws
(a main bank, one an octave up, a sub and an air layer) go through a driven filter and then the chain a lead
needs: widening, a gate in time with the music, a tempo delay and a large reverb. It does one thing, and uses both
of the FM-1's processor cores to do it.

[![License: MPL-2.0](https://img.shields.io/badge/license-MPL--2.0-blue.svg)](LICENSE)

![ANTHEM's screen while a note sounds: the sound's wave drawn as ridges, and six bars for the knobs](docs/img/screen.png)

[Watch the teaser on YouTube](https://www.youtube.com/watch?v=cxl9iOLZhI8): ANTHEM and FLOOR playing one track together, with both screens moving to the music.

## What it is

- **One voice**, played from the FM-1's keys with velocity and pressure, or from anything that sends MIDI.
- **Six pages of knobs:** main, envelope, motion, effects, gate and layers. A button a page, six knobs each.
- **Fourteen sounds:** six built in and eight places for your own. SAVE keeps them.
- **A trance gate:** sixteen patterns, in time with MIDI clock or its own tempo.
- **Every control is a MIDI controller**, so a sequencer can play the filter, the gate and the effects.
- **A screen that shows the sound:** the voice's own wave as ridges, moving as you turn the knobs.
- **It shares the FM-1 politely.** ANTHEM, its companion FLOOR, and BLOOM each keep what you saved when you swap
  between them.

FLOOR is the other half: kick, bass, drums, pad, pluck and risers for the same kind of track.

## Install

See the [manual](app/docs/MANUAL.md). You install at your own risk; the installer can put M-VAVE's own firmware
back.

## Build

```
git clone --recursive https://github.com/alextrzyna/fm1-anthem
sh base/tools/setup_toolchain.sh
sh build.sh            # app/build/anthem.fwsc
sh build.sh --host     # the simulator
sh app/tests/run_tests.sh
```

## Credits

By Alex Trzyna. Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal and felucca-bsp,
from Felucca by Leo Kuroshita, Hügelton Instruments. MPL-2.0.

M-VAVE and FM-1 are trademarks of their owners. ANTHEM is not affiliated with M-VAVE.
