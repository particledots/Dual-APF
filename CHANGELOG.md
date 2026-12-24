# Changelog

## 0.1.0 (milestone 1)

The first build, with everything in the approved plan.

- Two all-pass filters: channel 1 1-pole or 2-pole, channel 2 2-pole, each with a Phase slider (16 Hz to 16 kHz), a CV menu
  (LFO 1, LFO 2, side chain) and a CV Amount (±5 octaves).
- Routing: Channel 1, Parallel, Series, Mono to stereo, Stereo. Mix with the dry track, Level.
- Keys and Glide: MIDI notes move both filters, one octave per octave, as an AU MIDI-controlled effect.
- LFO 1 and LFO 2: 0.01 to 20 Hz or synced to Logic's tempo and bar, seven shapes.
- Ten presets, level matched; four from the manual's patches.
- The panel in the gold sections look, as the approved draft 1, with a live drawing of the routing, the phase and the level.
- The complete control list (18 controls, `check/golden/layout-0.1.0.txt`).
- Checks: the engine self-test (flat level and exact phase at 44.1, 48 and 96 kHz, every number in the README's table), the
  plugin-layer check, auval and pluginval as hard gates, engine CPU under 2% of one core.

Logic test (both Macs, 2026-12-24, run 51653682365): works, no issues. Sweeping and about as loud as bypassed; no crackles
dragging Phase or changing Routing; zoom and settings saved and reopened; Mono to Stereo wide; Bar Sweep in time; Keyed
Notches following the notes; Ogdoad's mapper moving Channel 1 Phase.
