# SGS 303 Design — Dual Arbitrary Function Generator

Build-ready design based on the Model 250e specification in the workspace guidelines (`Buchla Modulation Design Spec.md`, Model 250e section) plus owner decisions locked during co-design on 2026-12-11. Items labelled **clone decision** are deliberate choices where sources are silent; implement as written.

## 1. Identity and packaging

- Module spoken name: **SGS 303**. Description field subtitle: "Dual Arbitrary Function Generator — 16-stage dual voltage sequencer and arbitrary waveform generator, in the Buchla 250e manner."
- Plugin slug: `SGS303`. Brand: Warrior Audio Labs. Test build file: `SGS303-mac-arm64.vcvplugin`.
- Package lives in `SGS Buchla-style Modules/SGS303/`. Monophonic CV outputs (channel 1 only if polyphonic cables arrive).

## 2. Panel

- Size: **28HP wide (420 px) × standard Rack height (380 px)**.
- Left half (x 0–210): focused stage editor (top), External CV inputs (below it). Right half (x 210–420): global controls grid.
- Grid: three columns per half at local x = 35, 105, 175 (right half adds 210); rows y = 48, 100, 152, 204, 256, 308. Assign widgets row-major in tab order:
  - Left half: Stage selector, Voltage Set A, Voltage Set B, Stage Time, Pulse 1, Pulse 2, Voltage Source, Time Source, (empty), External A, External B, External C, External D, Time CV Input, Start Pulse Input, Stop Pulse Input, Clock Input, Addressing CV Input… — see build note.
  - Right half: the 18 global widgets of §4 in row-major order.
- **Build note:** the left panel zone must fit the 8 editor widgets plus the 10 input ports of §6 (18 widgets) in its 3×6 grid; the assignment above lists them in creation order and the implementer verifies bounds/overlap with the static check. Tab order (§4) is contractual; exact slot assignment follows this grid.
- Outputs row y=344: Voltage Set A Output (x=36), Voltage Set B Output (108), Stage Time CV Output (180), Pulse 1 Output (252), Pulse 2 Output (324), All Pulses Output (396).
- Screws: standard four corners. SVG (`res/SGS303.svg`, 420×380): title "SGS 303", subtitle "Dual Arbitrary Function Generator", section labels (Stage Edit, External, Global, Outputs) and small control labels. All text inside panel; artwork secondary.
- Widget creation order is the §4 tab order, independent of coordinates.

## 3. Architecture summary

Sixteen stages. Each stage stores Voltage Set A, Voltage Set B, a normalised time-knob position, Pulse 1/Pulse 2 assignments, and Voltage/Time source selections (Knob or External A–D) — all persisted in module JSON (§11). Both voltage sets advance together through the same stages at the same per-stage times. A third CV output carries stage time values. Interpolation turns the stage sequence into portamento or, at short times, an arbitrary waveform. One loop (start/end/repeat count), five pulse modes, voltage addressing, and Free/Clock timing (pulse-counted or BPM-counted) complete the engine.

## 4. Tab order (creation order, exact)

Stage editor: Stage selector, Voltage Set A, Voltage Set B, Stage Time, Pulse 1 switch, Pulse 2 switch, Voltage Source switch, Time Source switch.
Globals: Interpolate Voltages, Interpolate Times, Quantize Voltages, Quantize Times, Voltage Range, Time Range, Fixed Time Scale, Time CV Attenuverter, Pulse Mode, Stop Stage, Loop Enabled, Loop Start Stage, Loop End Stage, Loop Repeat Count, Addressing Mode, Time Mode, Clock Counting, Clock Division.
Inputs: External A CV, External B CV, External C CV, External D CV, Time CV Input, Start Pulse Input, Stop Pulse Input, Clock Input, Addressing CV Input, Addressing Pulse Input.
Outputs: Voltage Set A Output, Voltage Set B Output, Stage Time CV Output, Pulse 1 Output, Pulse 2 Output, All Pulses Output.

Totals: **28 parameters, 10 inputs, 6 outputs** (44 tab stops). Start and Stop buttons are tabbed immediately after Clock Division, before the input ports (see §9).

## 5. Parameters (IDs are build contract)

Editor: Stage 0, Voltage A 1, Voltage B 2, Stage Time 3, Pulse 1 4, Pulse 2 5, Voltage Source 6, Time Source 7.
Globals: Interpolate Voltages 8, Interpolate Times 9, Quantize Voltages 10, Quantize Times 11, Voltage Range 12, Time Range 13, Fixed Time Scale 14, Time CV Attenuverter 15, Pulse Mode 16, Stop Stage 17, Loop Enabled 18, Loop Start 19, Loop End 20, Loop Repeat 21, Addressing Mode 22, Time Mode 23, Clock Counting 24, Clock Division 25, Start Button 26, Stop Button 27.
`PARAMS_LEN = 28`.

| Parameter | Widget | Range / labels | Default | Randomize |
|---|---|---|---|---|
| Stage selector | RoundBlackSnapKnob | 1–16 (display offset +1) | 1 | On (display only; see §11) |
| Voltage Set A / B | RoundBlackKnob normalised 0–1 | Custom quantity (§7) | 0 | On (selected stage only via Rack; §11 menu randomizes all) |
| Stage Time | RoundBlackKnob normalised 0–1 | Custom quantity (§7) | 100 ms position in All span | On |
| Pulse 1 / Pulse 2 | CKSS switches | Off/On | Stage 1: P1 On, P2 Off; others Off | **Off** (stored stage data; §11) |
| Voltage Source / Time Source | CKSS switches | 0 Knob, 1 In A, 2 In B, 3 In C, 4 In D | 0 Knob | **Off** |
| Interpolate Voltages / Times | CKSS switches | Off/On | Off | **Off** |
| Quantize Voltages / Times | CKSS switches | Off/On | Off | **Off** |
| Voltage Range | CKSS switch | 0 All 0–10 V, 1 Half 0–5 V, 2 Quarter 0–2.5 V, 3 Low 0–1 V | 0 All | **Off** |
| Time Range | CKSS switch | 0 All 0.1 ms–10 s, 1 Fast 0.1 ms–100 ms, 2 Medium 1 ms–1 s, 3 Slow 100 ms–10 s | 0 All | **Off** |
| Fixed Time Scale | RoundBlackKnob log normalised | ×0.01–×100, `10^(−2+4v)` | ×1 (v=0.5) | On |
| Time CV attenuverter | RoundBlackKnob | −1…+1 | +1 | On |
| Pulse Mode | RoundBlackSnapKnob/switch | 0 Start/Stop, 1 Advance, 2 Sustain, 3 Enable, 4 Stop at Stage | 0 | **Off** |
| Stop Stage | RoundBlackSnapKnob | 1–16 | 16 | On |
| Loop Enabled | CKSS switch | Off/On | Off | **Off** |
| Loop Start / End | RoundBlackSnapKnobs | 1–16 | 1 / 16 | On |
| Loop Repeat Count | RoundBlackSnapKnob | 1–16 **additional** repeats | 1 | On |
| Addressing Mode | CKSS switch | 0 Off, 1 Continuous, 2 Strobed | 0 Off | **Off** |
| Time Mode | CKSS switch | 0 Free Time, 1 Clock Divisions | 0 Free | **Off** |
| Clock Counting | CKSS switch | 0 Pulse counting, 1 BPM counting | 0 Pulse | **Off** |
| Clock Division | RoundBlackSnapKnob | 0 32nd, 1 16th triplet, 2 16th, 3 8th triplet, 4 8th, 5 Quarter triplet, 6 Quarter (fractions of a beat: 1/8, 1/6, 1/4, 1/3, 1/2, 2/3, 1) | 6 Quarter | **Off** |
| Start / Stop buttons | VCVButton momentary | Press to run / stop (§9) | — (momentary) | **Off** (momentary buttons do not randomize) |

Names (exact pattern): "Stage", "Voltage set A", "Voltage set B", "Stage time", "Pulse 1 assignment", "Pulse 2 assignment", "Voltage source", "Time source", "Interpolate voltages", "Interpolate times", "Quantize voltages", "Quantize times", "Voltage range", "Time range", "Fixed time scale", "Time CV attenuverter", "Pulse mode", "Stop stage", "Loop enabled", "Loop start stage", "Loop end stage", "Loop repeat count", "Addressing mode", "Time mode", "Clock counting", "Clock division".

## 6. Ports (IDs are build contract)

Inputs in tab order: External A 0, External B 1, External C 2, External D 3, Time CV 4, Start Pulse 5, Stop Pulse 6, Clock 7, Addressing CV 8, Addressing Pulse 9. `INPUTS_LEN = 10`.
Outputs: Voltage Set A 0, Voltage Set B 1, Stage Time CV 2, Pulse 1 3, Pulse 2 4, All Pulses 5. `OUTPUTS_LEN = 6`.

Names (exact): "External A CV input", "External B CV input", "External C CV input", "External D CV input", "Time CV input", "Start pulse input", "Stop pulse input", "Clock input", "Addressing CV input", "Addressing pulse input", "Voltage set A output", "Voltage set B output", "Stage time CV output", "Pulse 1 output", "Pulse 2 output", "All pulses output".

## 7. Editor quantities, ranges, and effective values

All reads sanitised (`isfinite`) and clamped. Stage data is stored normalised: voltage positions 0–1, time position 0–1.

- **Voltage display:** volts = position × selected Voltage Range max (10/5/2.5/1). String: volts (`%.2g V` style) plus semitone/note equivalent at 0.1 V per semitone from C0 (e.g. "0.7 V, A1"). While Quantize Voltages is on, display speaks the quantised volts (nearest 0.1 V grid) for the selected stage; stored position unchanged. `setDisplayValue(volts)` sets position = volts/max.
- **Stage time display:** seconds = span log mapping of position within the selected Time Range (All: 0.1 ms–10 s over 5 decades; Fast: 0.1 ms–100 ms; Medium: 1 ms–1 s; Slow: 100 ms–10 s). While Quantize Times is on, display speaks the snapped 1-2-5-grid seconds (§8). Formatting ms below 1 s, seconds above.
- **Fixed Time Scale display:** effective multiplier snapshot while Time CV is patched: log position = `clamp(knobPos + atten×clamp(timeCv/10,−1,1), 0, 1)` → `10^(−2+4·pos)`, spoken like "×2.5". Unpatched: knob multiplier.
- **Clock Division display:** while Clock Input is connected and a BPM measurement is valid (§10), the string appends the measured BPM, e.g. "Quarter note, 120 BPM measured". Otherwise the division name alone.
- Editor sync/apply follows the suite pattern: on Stage selector change, sync editor params from stored stage; every sample, apply editor params back into the selected stored stage (sanitised/clamped, with random-range swap not applicable here).

## 8. Effective stage values (locked order)

For stage s at runtime, in order:

1. **Voltage source:** if Voltage Source = Knob, base volts = position × Voltage Range max. If A–D, base volts = `clamp(externalInput/10, 0, 1) × rangeMax` (both sets use the same external value, locked).
2. **Quantize Voltages:** if on, round each set's volts to the nearest 0.1 V (clamped to range).
3. **Time source:** if Time Source = Knob, base seconds = position mapped in the selected Time Range. If A–D, normalised = `clamp(externalInput/10, 0, 1)`, seconds = same span mapping (locked).
4. **Quantize Times:** if on, snap seconds to the nearest 1-2-5 decade grid value within the span (values 0.1,0.2,0.5,1,2,5 × 10^k ms across the span bounds, clamped to span).
5. **Duration:** Free mode: `baseSeconds × fixedScaleEffective`, minimum one sample period. Clock mode: §10.
6. **Stage Time CV output value:** the pre-scale seconds from step 4 (volts = seconds clamped 0–10), smoothed by Interpolate Times (§12).

## 9. Transport, pulse modes, and stage advance (locked)

State: `running` (saved in JSON, default false), `currentStage`, `stageElapsed`, `loopRepeatsRemaining`, `haltedAtStopStage`. Start/Stop are **momentary buttons** (VCVButton parameters 26/27, tabbed after Clock Division per §5). Start/Stop pulse inputs are edge-triggered at ≥1 V.

- Start (button or pulse edge): `running = true`. If `haltedAtStopStage` was set, advance to the next stage immediately (respecting loop) and clear the halt.
- Stop (button or pulse edge): `running = false`; elapsed and stage are retained.
- **Advance mode ignores Start/Stop pulse inputs entirely** (buttons still work).
- Stage timing per Pulse Mode (Free mode; Clock mode in §10):
  - Start/Stop and Advance: `stageElapsed += dt` while running.
  - Sustain: while the Stop Pulse *input level* is ≥1 V, elapsed is frozen; otherwise it advances.
  - Enable: elapsed advances only while the Start Pulse *input level* is ≥1 V; otherwise frozen mid-stage.
  - Stop at Stage: advances like Start/Stop; on completing the Stop Stage's duration, sets `running=false`, `haltedAtStopStage=true` instead of advancing.
- Completion (`elapsed ≥ duration`, duration re-evaluated live each sample): compute next stage (§12 loop rules), move there, `elapsed = 0`, fire that stage's assigned pulses (1 ms at 10 V) on Pulse 1, Pulse 2, and All (if either assigned). At most one advance per sample.
- While not running, outputs hold the current stage's values (with interpolation frozen at the current progress) and no pulses fire.

## 10. Clock timing, BPM measurement, and counting modes (locked)

- **Pulse counting (default):** each Clock rising edge adds 1 to a fractional accumulator (reset on entering the stage). Stage completes when accumulator ≥ division beats (fractions §5). Within-stage progress for interpolation = accumulator/division, optionally smoothed between pulses using the measured BPM estimate below. Requires `running` (§9).
- **BPM counting:** stages are timed in seconds: `duration = divisionBeats × 60 / measuredBpm`, advanced by sample time while running. If no valid measured BPM exists, elapsed freezes.
- **BPM measurement (suite tracker rules):** on each Clock rising edge, interval = sampleTime since the previous edge. First edge: time-only. Derived BPM = clamp(60/interval, 30, 300) assuming beat pulses. A measured BPM is valid while its age ≤ 2× the last interval; an interval longer than that discards the previous measurement (next edge re-measures). Unpatched Clock clears the measurement immediately. The measurement feeds the §7 display, Pulse-counting interpolation smoothing, and BPM-counting durations. It never advances stages by itself in Pulse mode.

## 11. Stored stage data, JSON, menu actions, randomize (locked)

- `dataToJson`: `{ "running": bool, "stages": [ {va, vb, timePos, pulse1, pulse2, voltSource, timeSource} ×16 ] }` with values sanitised/clamped on save. `dataFromJson`: type-check every field, clamp positions 0–1, sources 0–4, booleans as booleans; missing stage fields keep current values. After load: currentStage=0, elapsed=0, loop repeats initialised (§12), clock tracker cleared, editor synced to stage 1.
- **Menu actions** (all wrapped in `history::ModuleChange` with spoken names, EasyCords-style `withHistory`): "Clear all stages" (voltages 0, time position for 100 ms in All span, pulses off except stage 1 Pulse 1, sources Knob), "Copy stage to next stage" (selected stage copied to the following stage, wrapping), "Randomize all stages" (§11 algorithm), "Capture external voltage to selected stage" (if Voltage Source is A–D, set both stored voltage positions from that input clamped through §8 step 1 without the range scale — store position = clamp(ext/10,0,1)), "Capture external time to selected stage" (if Time Source is A–D, store time position = clamp(ext/10,0,1)).
- **Randomize** (`onRandomize` override): randomize every stored stage — voltage positions uniform 0–1, time positions uniform 0–1, each pulse assignment 25% On, sources unchanged — then call base `Module::onRandomize` for global continuous parameters (Fixed Scale, Time CV Attenuverter, Stop Stage, loop knobs). Structural switches (interpolation, quantize, ranges, pulse mode, addressing, time mode, counting, division, loop enabled, sources) have `randomizeEnabled=false`. Editor resyncs to the selected stage afterwards.
- **Reset** (`onReset`): all stages to defaults (voltages 0, time position for 100 ms in All span — note: position is range-independent storage; the *displayed* default follows the restored All range, pulses: stage 1 Pulse 1 only, sources Knob), running=false, currentStage=0, elapsed=0, loop repeats initialised, clock tracker and accumulator cleared, halted flag cleared. Rack restores parameter defaults as usual.

## 12. Loop and addressing rules (locked)

- **Next-stage function:** if Loop Enabled and current == Loop End and `loopRepeatsRemaining > 0`: next = Loop Start, decrement remaining. Else next = current+1 mod 16; if next == Loop Start and current ≠ Loop End (entering the loop from outside), set `loopRepeatsRemaining = Loop Repeat Count` (additional repeats, §5). Initialise remaining = Repeat Count on reset/load/start-from-halt. If Loop Start > Loop End the loop never triggers (no swap).
- **Interpolation preview** uses this same next-stage function without mutating counters.
- **Addressing:** zones `clamp(floor(clamp(addrCv,0,10)/10 × 16), 0, 15)`. Continuous: whenever the addressed stage differs from current, jump immediately (elapsed=0, fire pulses, loop-entry rule applied); when the current stage completes its duration while the same address holds, restart the same stage (elapsed=0, fire its pulses again) instead of advancing — except Stop-at-Stage halting still applies on completion. Strobed: on Addressing Pulse rising edge, jump to the addressed stage (elapsed=0, fire pulses), then advance normally until the next strobe. Addressing works in both Time Modes (duration rules of §10 apply to the addressed stage).

## 13. Outputs (locked)

- Voltage A/B: if Interpolate Voltages off, the current stage's effective volts (§8); if on, linear interpolation from current to next-stage effective volts by within-stage progress (elapsed/duration in Free/BPM modes; accumulator fraction, BPM-smoothed, in Pulse mode), clamped 0–10 V.
- Stage Time CV: §8 step 6 value; if Interpolate Times on, linear interpolation between current and next stage time-values by the same progress; clamped 0–10 V.
- Pulses: 1 ms at 10 V on stage entry per assignments; All = Pulse1 OR Pulse2 assignments of the entered stage.

## 14. Factory presets (five, locked set)

Files in `presets/SGS303/*.vcvpreset` (params array + `data` with running=false and full stage arrays). Stage values below are semitones for voltage sets (0.1 V per semitone, §7 display convention); build converts to normalised positions (volts/10 in All range). Common: sources Knob, Quantize off, Voltage/Time Range All, Fixed Scale ×1, Addressing Off, Time Mode Free unless stated, Pulse Mode Start/Stop unless stated.

| Preset | Stages | Globals |
|---|---|---|
| Step Sequencer | A semis [0,2,4,7,9,12,9,7,0,2,4,7,9,12,14,12], B = A+12 semis capped at 100, times 250 ms, Pulse 1 on stages 1,5,9,13 | Interpolate off |
| Portamento Melody | A semis [0,7,12,7,0,7,12,16,12,7,0,7,12,7,4,0], B = A, times 500 ms | Interpolate Voltages on |
| Arbitrary Waveform | A volts sine over 16 stages (0,2.5,5,7.5,10,7.5,5,2.5 then mirror), B = 10−A volts, times 1 ms | Interpolate Voltages on |
| Looping Pattern | A semis [0,2,4,7,9,12,9,7] then zeros, B = A, times 200 ms, Pulse 1 on 1,5 | Loop on, Start 1, End 8, Repeat 3 |
| Clock Sync Sequence | A semis as Step Sequencer, B = A+12 capped, times 100 ms (ignored in Clock mode) | Time Mode Clock, Counting Pulse, Division Quarter |

## 15. Package file structure and verification (build contract)

```
SGS303/
  Makefile
  plugin.json               (slug SGS303, name "SGS 303", brand Warrior Audio Labs, version 2.0.0, GPL-3.0-or-later)
  src/plugin.cpp
  src/SGS303.cpp            (module + widget per §§2–13)
  src/StageSequencer.hpp    (Rack-free stage/loop/addressing/effective-value logic)
  res/SGS303.svg            (420×380 panel per §2)
  presets/SGS303/*.vcvpreset (five files per §14)
```

Per `docs/Build-Checklist.md`, plus SGS 303-specific tests (standalone harness against `StageSequencer.hpp`):

1. Advance timing: equal 100 ms stages at Fixed Scale ×1 visit stages 1→16→1 with measured durations ±1 sample; Fixed Scale ×2 halves durations.
2. Loop: Start 1 End 8 Repeat 3 (additional) plays stages 1–8 four times total, then continues 9…16, verified by index trace.
3. Interpolation: midpoint of a 0→10 V transition reads 5 V in both sets; Stage Time CV interpolation midpoint matches.
4. Quantize: Voltage 0.73 V displays/outputs 0.7 V with Quantize on; Time 130 ms snaps to the 100 ms grid value in All span.
5. External sources + Fix capture: stage with Voltage Source = In C follows the C input; menu capture copies it into stored position and Knob source then reproduces it.
6. Addressing: Continuous voltage sweeps visit zones in order and hold/repeat the addressed stage; Strobed jumps only on pulses.
7. Clock: Pulse mode at 2 pulses/beat with Quarter division advances every 2 pulses; BPM mode at measured 120 BPM advances a Quarter stage every 500 ms ±2%; stale-BPM pause after clock removal in BPM mode.
8. Persistence: JSON round-trip preserves all stage fields; corrupted values (out-of-range positions/sources, wrong types) clamp/default safely.
9. Static: **28 params / 10 inputs / 6 outputs** once each in §4 order (Start/Stop buttons after Clock Division); no duplicates; widgets inside 420×380.
10. Compile clean + `-Wall -Wextra` syntax clean. Owner VoiceOver/ear test at build-cycle end.

## 16. Clone decisions and deviations summary

- Stage time range 0.1 ms–10 s, voltage ranges, 1-2-5 time quantize grid, and external-time log mapping are clone choices (§§5,7,8); hardware ranges are unpublished for times.
- Clock Divisions replace hardware MIDI clock divisions (§10); BPM measurement follows this project's suite tracker rules.
- One loop only (§12), per the clone specification's single loop editor; hardware nested-loop behaviour beyond that is not claimed.
- Fix capture as two menu actions (§11); hardware button/LED workflow is replaced for RackAccess.
- No hidden shorting-bar or preset-manager behaviour; explicit ports and Rack presets only.

## 17. Acceptance criteria

Complete when implemented exactly as above, Build Checklist Gates 1–8 pass (including §15 tests), the five presets load and fully determine the documented sounds, packaging/installation is hash-verified on go-ahead, and the plain-English completion report is delivered with owner runtime testing pending at build-cycle end.
