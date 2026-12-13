# SGS 303

About SGS [Special Synthesis Group]

This is something very special for VCV rack. SGS, [special synthesis group] SGS is a collection of modules inspired by the Buchla synthesis paradigm. These modules cover synthesis itself, effects, and sequencing. They are completely 100% compatible with rack access and they should be 100% usable by those blind users with screen readers. These plugins are vibe-coded with AI, specifically open code. I am not a software developer and I do not claim to be. For a list of the plugins and what they do, please see that in the section below this one. If you are a user, feel free to enjoy these plugins and if you are a developer and feel that you can make a meaningful contribution to these plugins, then please feel free to submit that contribution for review.

Plug-in list with Descriptions.

- **SGS 300**Channel … — Wavetable complex oscillator.
- **SGS 301**Channel … — Analog complex oscillator.
- **SGS 302**Channel … — Quad function generator.
- **SGS 303**Channel … — Dual arbitrary function generator and sequencer.
- **SGS 304**Channel … — Quad sequential voltage source.
- **SGS 305**Channel … — Source of uncertainty.
- **SGS 306**Channel … — Uncertainty source and dual filter.
- **SGS 307**Channel … — Quad control voltage processor.
- **SGS 308**Channel … — Triple envelope tracker and preamplifier.
- **SGS 309**Channel … — Frequency shifter and balanced modulator.
- **SGS 310**Channel … — Quad dynamics manager (lowpass gates).
- **SGS 311**Channel … — Triple morphing filter.
- **SGS 312**Channel … — Spectral processor.
- **SGS 313**Channel … — Combined Music Easel voice.
- **SGS 314**Channel … — Standalone spring reverb.

## About this module

Dual Arbitrary Function Generator — 16-stage dual voltage sequencer and arbitrary waveform generator, in the Buchla 250e manner, accessible for RackAccess.

## Controls

| Control | Range | Default |
|---|---|---|
| Selected stage | 0. to 15. | 0. |
| Selected stage voltage A | 0. to 1. | 0. |
| Selected stage voltage B | 0. to 1. | 0. |
| Selected stage time | 0. to 1. | 0.6 |
| Selected stage pulse 1 | 0. to 1. | 0. |
| Selected stage pulse 2 | 0. to 1. | 0. |
| Selected stage voltage source | 0. to 4. | 0. |
| Selected stage time source | 0. to 4. | 0. |
| Interpolate voltages | 0. to 1. | 0. |
| Interpolate times | 0. to 1. | 0. |
| Quantize voltages | 0. to 1. | 0. |
| Quantize times | 0. to 1. | 0. |
| Voltage range | 0. to 3. | 0. |
| Time range | 0. to 3. | 0. |
| Fixed time scale | 0. to 1. | 0.5 |
| Time CV attenuverter | -1. to 1. | 1. |
| Pulse mode | 0. to 4. | 0. |
| Stop stage | 0. to 15. | 15. |
| Loop enabled | 0. to 1. | 0. |
| Loop start stage | 0. to 15. | 0. |
| Loop end stage | 0. to 15. | 15. |
| Loop repeat count | 0. to 15. | 0. |
| Addressing mode | 0. to 2. | 0. |
| Time mode | 0. to 1. | 0. |
| Clock counting | 0. to 1. | 0. |
| Clock division | 0. to 6. | 6. |
| Start button | button | — |
| Stop button | button | — | Channel … ## Ports

Inputs: **External A CV input**, **External B CV input**, **External C CV input**, **External D CV input**, **Time CV input**, **Start pulse input**, **Stop pulse input**, **Clock input**, **Addressing CV input**, **Addressing pulse input**.

Outputs: **Voltage set A output**, **Voltage set B output**, **Stage time CV output**, **Pulse 1 output**, **Pulse 2 output**, **All pulses output**.

## Building from source

Requirements: [VCV Rack](https://vcvrack.com/) 2.x and the
[Rack SDK](https://vcvrack.com/downloads/) for your platform, plus GNU Make and a
C++11 compiler. This plugin has no extra dependencies.

```
export RACK_DIR=/path/to/Rack-SDK
make            # build plugin.dylib / plugin.dll / plugin.so
make dist       # create dist/SGS303-<version>-<os>-<cpu>.vcvplugin
make install    # build and install into your Rack user plugins folder
```

On Windows, build inside MSYS2 (mingw64 shell) with the Windows Rack SDK.
GitHub Actions builds all four packages (macOS x64 and ARM64, Windows x64,
Linux x64) on every push; pushing a tag such as `vv2.0.0` publishes them as a
GitHub Release (the tag must match the version in `plugin.json`).

## Installation

Manual install: unzip the `.vcvplugin` package into Rack’s user plugins folder
(`Documents/Rack2/plugins-mac-arm64/` on macOS ARM64, `plugins-win-x64/` on
Windows, `plugins-lin-x64/` on Linux), then restart Rack. Or use `make install`
when building from source.

## Licence and origins

SGS303 is free software under the **GNU General Public License v3.0 or later**Channel … (see the `LICENSE` file). It is an accessible, RackAccess-first module in the
Buchla manner, designed for keyboard and VoiceOver operation with standard
Rack widgets only. Voltage standards align completely with VCV Rack
(1 volt per octave pitch throughout). Design documentation: `docs/` in this
repository.
