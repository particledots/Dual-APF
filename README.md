# DUAL-APF

An original AU audio effect for Logic Pro (and a VST3): two all-pass filters whose phase you move. Together, or mixed with
the dry track, they make classic phase shifting, moving stereo width and a Doppler-like wobble. It can also follow MIDI
notes. It is inspired by the Instruō dåpf dual all-pass filter. It is not a copy, contains no Instruō code or artwork, and is
not affiliated with Instruō. The module is analogue; its manual was used only to understand what the controls do.

In Logic: **Audio Units > particledots > DUAL-APF** (Audio FX slot), or **AU MIDI-controlled Effects > particledots >
DUAL-APF** (instrument slot of a Software Instrument track).

Status: **finished. 0.1.0 (milestone 1, the only one planned) tested in Logic on both Macs and works.**

## What you will and will not hear

An all-pass filter leaves every frequency at its own level and only turns its phase.

- **The filters alone, not moving**: almost nothing.
- **The filters alone, moving**: a slight pitch wobble, stronger when fast (the Doppler preset).
- **Mixed with the dry track**: the classic phaser. At Mix 50% one 2-pole channel cuts one deep notch, both in series two.
- **Parallel, no dry**: also a phaser, but only while the sliders are apart. Set the same they do nothing; from about 2.5
  octaves apart there are two deep notches.
- **Channel 1 left, channel 2 right**: width, best on headphones. Played back in mono it becomes the Parallel sound.
- **1-pole and dry**: no notch; the treble gets softer above the slider's frequency.

## The panel

The gold "sections" look of the particledots plugins (the colours, fonts and drawing helpers of Anamnesis 0.3.1's
`Style.h`, by way of Resona 0-47), as the approved draft: `docs/panel-draft-1-approved.png` and
`docs/routings-draft-1-approved.png`; the real panel: `docs/panel-0.1.0.png` (every Actions run also draws fresh pictures,
the `panel-pictures` download).

- **Channel 1** and **Channel 2**: the **Phase** fader (its scale in Hz; 0° and 180° or 360° at its ends as on the module),
  **Poles** (channel 2 is always 2-pole), the **CV** menu and its **Amount**. The small blue mark beside a fader shows where
  notes and CV have moved it.
- **Routing · Live**: the Routing menu, a drawing of what it connects, each channel's phase, and the level you hear at every
  frequency (worked out from the settings, before Level).
- **Keys** (Keys, Glide), **LFO 1**, **LFO 2** (Rate, Shape, Sync, and a lamp following the LFO), **Presets** (the same list as
  Logic's, with three lines about the one chosen), **Output** (Mix, Level, the output lights).
- Gold lines from the LFOs show true connections only. A control that does nothing at the moment is dimmed.
- The window is 960 x 578 at 100%. **Zoom** (75 to 200%) is saved with the project.

## Installing

Unzip the `DualApf-macOS` package and double-click `Install-Unofficial-Plugin.command` (it asks for your Mac password once and
installs the AU). `INSTALL.txt` in the package has the manual steps too. Universal binary (Apple Silicon and Intel), macOS
11 or newer, ad-hoc signed.

## Two ways to use it in Logic

- **As an effect**: put it in an **Audio FX** slot (mono, stereo, or mono-to-stereo). No MIDI reaches it there.
- **Played by MIDI**: make a **Software Instrument** track, click its instrument slot and choose **AU MIDI-controlled Effects >
  particledots > DUAL-APF**. In its **Side Chain** menu (top right of its window) choose the audio track to use, and mute that
  audio track (a muted track still feeds it). Notes then move both filters. While the track input has been silent for 2
  seconds and the side chain plays, the side chain stands in for the track (as in Resona 0-47).
- **Your LFO plugins' mappers** (Ogdoad, Strange Drift, Func Tione and the others) can move both Phase sliders when DUAL-APF is on
  the same Software Instrument track, below the mapper. They update about every 6 ms, so above roughly 30 to 50 Hz they turn
  gritty; the built-in LFOs do not. Audio tracks have no MIDI FX slots: use the built-in LFOs or automation there.

## The controls (18, fixed in 0.1.0)

| Control | Range | First load |
|---|---|---|
| Routing | Channel 1, Parallel, Series, Mono to stereo, Stereo | Series |
| Channel 1 Phase | 16 Hz to 16 kHz | 358 Hz |
| Channel 1 Poles | 1-pole, 2-pole | 2-pole |
| Channel 1 CV | Off, LFO 1, LFO 2, Side chain | LFO 1 |
| Channel 1 CV Amount | −100 to +100% (full = ±5 octaves) | +30% |
| Channel 2 Phase | 16 Hz to 16 kHz | 1.43 kHz |
| Channel 2 CV | Off, LFO 1, LFO 2, Side chain | LFO 2 |
| Channel 2 CV Amount | −100 to +100% (full = ±5 octaves) | +30% |
| Keys | 0 to 100% (100% = one semitone per note, from middle C) | 100% |
| Glide | off, 5 ms to 2 s (99% of the way) | off |
| LFO 1 Rate / Shape / Sync | 0.01 to 20 Hz, or 8 bars to 1/32; Sine, Triangle, Saw up, Saw down, Square, Random steps, Random smooth | 0.24 Hz, Sine, off |
| LFO 2 Rate / Shape / Sync | the same | 0.17 Hz, Triangle, off |
| Mix | 0 to 100% | 50% |
| Level | off, up to +12 dB (the whole output) | +2 dB |

The full list with ids is `check/golden/layout-0.1.0.txt`, which every build checks. Controls may later be added at the end,
never changed.

**Routing**: *Channel 1*: channel 1 alone. *Parallel*: both channels side by side, added at half level each. *Series*: channel 1
into channel 2. In these three, left and right each have their own filters with the same settings. *Mono to stereo*: left and
right added to mono, then channel 1 on the left and channel 2 on the right. *Stereo*: left through channel 1, right through
channel 2. On a mono track with a mono output the last two are the same as Parallel. The dry part of Mix is always your
track as it came in. Mix 0% with Level at 0 dB gives the track back unchanged, bit for bit.

## Factory presets

Level matched within 1 dB (pink noise, a drum loop and a bass line). A preset sets every control.

| Preset | What it is |
|---|---|
| Init | The first-load settings: both in series, half dry, both LFOs moving slowly. |
| Mono Phase-Shifting | Manual patch 1: channel 1, a sine LFO. Half dry is added (the manual has none), or it could hardly be heard. |
| Serial Mono Phase-Shifting | Manual patch 2: both channels added (Parallel), no dry, a sine on channel 1, a triangle on 2. |
| Mono to Stereo Phase-Shifting | Manual patch 3: one sound, channel 1 left, channel 2 right, no dry, the same two LFOs. |
| Stereo Phase-Shifting | Manual patch 4: left through channel 1, right through channel 2, no dry, the same two LFOs. |
| Doppler | A 5 Hz sine on both in series, no dry: a pitch wobble. |
| Still Width | Mono to stereo, no dry, nothing moving. |
| Bar Sweep | A triangle one bar long on both, in time with Logic, half dry. |
| Random Drift | Stereo, half dry, each side drifting at random. |
| Keyed Notches | Notes: the lower of two notches sits on the note played. |

## The numbers (tested on every build)

| What | Promised | Measured |
|---|---|---|
| Level of the filters alone, 20 Hz to 20 kHz, at 44.1, 48 and 96 kHz | flat | within 0.000001 dB |
| Their phase against 1-pole and 2-pole theory | the same | within 0.0001° |
| At the slider's frequency | 90° (1-pole), 180° (2-pole) | 90°, 180° |
| Slider end to end, a 1 kHz tone at 48 kHz | near the manual's 180° and 360° | 174°, 348° |
| One channel and dry: the notch | at the slider's frequency | within 0.01 cents, deeper than 60 dB |
| Keys 100%, C2 to C7 | in tune | within 0.01 cents |
| Swept ±5 octaves at up to 6 kHz | energy out = energy in | within 0.00001 dB |
| Every control jumping end to end on a full 100 Hz sine | no click | at most −61 dB above 5 kHz |
| First load | clearly moving, as loud as the track | six test tones move by 40 dB or more; +0.4 dB on pink noise |
| Delay (latency) | none | none |
| CPU of the engine, worst case, one core at 48 kHz | under 2% | under 1% (each run prints its own) |

There is no oversampling: that is what makes the level exactly flat with no delay. The phase is exact at the slider's
frequency; away from it, near the top of the range, it differs from an analogue filter's: per stage by up to 7° below 2 kHz
and 21° below 10 kHz at 44.1 kHz, 6° and 17° at 48 kHz, 2° and 4° at 96 kHz.

## Decisions (from the manual, and where it does not say)

1. **How the jacks are normalled**: input 2 feeds both channels when input 1 is empty, and channel 1's output is added to output
   2 when output 1 is empty. The Routing menu stands in for the cables.
2. **"Serial Mono" is not serial**: the manual uses that name but describes "two parallel all-pass filter stages" added together. That
   is Parallel here. Series (one into the other) is an addition.
3. **The slider's range**: not in the manual. 16 Hz to 16 kHz, as Resona 0-47's Coarse.
4. **Up is higher**: the slider's 0° to 360° runs upwards as on the module; up means a higher frequency.
5. **The 2-pole filter** is two equal 1-pole stages (the manual does not say).
6. **1-pole and dry** keeps the bass and softens the treble (the manual does not say which way round).
7. **Parallel adds at half level each**, so it never gets louder than the track; the module's manual asks you to turn the input
   down instead.
8. **Modulation**: the plugin has no jacks, so the two LFOs and the side chain stand in for the CV inputs, and MIDI notes for 1V/oct.

## Later (ideas, not built unless asked)

- Feedback around the filters (a stronger, more resonant phaser). Not on the module.
- An envelope as a CV source.
- Built-in oscillators, as in Resona 0-47.
- Tidy, with the next build: the description stored inside the plugin file (not shown in Logic's menus) is cut short after
  "inspired by the Instruo dapf", because of a semicolon in `plugin/CMakeLists.txt`.

## How it is built and checked

GitHub Actions builds everything; nothing is compiled on a Mac by hand. Every push runs:

- **Engine self-test** (`engine/tests`, plain C++, no Logic): everything in the table above, every routing, the LFOs and their sync,
  CV depth, Glide, random automation of everything every 32 samples from 44.1 to 192 kHz, silence, broken input, the side chain
  standing in, the presets' levels, and **CPU with a hard limit of 2% of one core at 48 kHz**.
- **Plugin-layer check** (`check/`, `DualApfCheck`): the control list against the stored one, saved projects, hosting like Logic
  (mono, stereo, mono-to-stereo, 44.1 to 192 kHz, odd block sizes, notes, bypass), no latency, Logic's tempo reaching the LFOs,
  the panel (every text fitting and touching no other in 80 combinations of routing and CV and in every preset, at five zoom
  sizes, the dimming rules, the drawing cost), heavy automation, the presets.
- **macOS build**: AU and VST3, universal binary checked with `lipo`, ad-hoc signed, Apple's `auval` (a hard gate), `pluginval` at
  strictness 5 for AU and VST3 (also a hard gate), the package, and a private draft release holding it.

Layout: `engine/` (the sound: plain C++17, no JUCE, reusable), `plugin/` (the AU / VST3 wrapper, controls, panel), `check/`
(the plugin-layer check), `tools/install/` (the shared installer, unchanged).

Codes (fixed for good): AU type `aumf` (MIDI-controlled effect), plugin code `Dapf` (used by no other public particledots
repository when chosen), manufacturer `Pdot`, bundle id `com.particledots.dualapf`, internal name `DualApf`, name in Logic
`DUAL-APF`.

## Reused code (all from particledots repos)

- **Resona 0-47** (the template): the repo layout, workflow, check program, README and CHANGELOG style, the installer
  (unchanged), `Style.h`, the knobs, faders, switches and menus, stored-artwork drawing, the LFOs and their sync, Glide, the
  MIDI-controlled effect with its side chain and silent-track rule, the preset layout and level-matching material.
- **New**: the all-pass engine (each stage a rotation, so no sweep can build up level), the routings, menus that cross-fade
  without clicks even when changed in mid-change, the panel's routing drawing and graphs, the presets.

Fonts: Space Grotesk (SIL Open Font License, `plugin/Fonts/OFL-SpaceGrotesk.txt`) and, for the title, Marcellus (SIL Open Font
License, `plugin/Fonts/OFL-Marcellus.txt`), both built into the plugin.

## Test results

**Milestone 1 (0.1.0), 2026-12-24: works.** M4 Mac mini (macOS Tahoe, Logic Pro 11.2.2) and Intel Mac (macOS 12.7.8, Logic
Pro 10.7.8), run 51653682365. Bryn's report: "everything works perfectly and as described. no issues that i could detect".

The test list, on both Macs:

- Installed with the installer; as an Audio FX on a stereo track: a clear sweeping sound, about as loud as with the plugin off.
- Both Phase sliders dragged quickly from end to end and all five Routing choices while playing: no crackles or pops.
- Zoom 150% and the settings, saved and reopened: came back.

And on at least one Mac:

- Mono to Stereo Phase-Shifting on headphones: wide and moving. Bar Sweep: once per bar, in time with the song.
- As an AU MIDI-controlled effect with a side chain, Keyed Notches: the sound follows the notes.
- Ogdoad and its mapper on the same track, Learn on Channel 1 Phase: the slider moves.
