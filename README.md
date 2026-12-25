# GreasyCratez Ladderz 0.3.1

![Ladderz](docs/screenshots/ladderz.png)

Standalone instrument • real knobs • tap-to-plug patchbay • step sequencer

East Coast synthesis is the subtractive kind: start with something rich, overdrive it, then carve it with a steep filter and a
snappy envelope. Ladderz is our own East Coast modular, wired and ready to play, with a patchbay for when you want to break
the rules. It is the counterpart of [Voltz](https://github.com/GreasyCratez/Voltz), our West Coast one.

## What is in it

- **Three oscillators** with seven waves each (triangle, shark, saw, ramp, square, pulse, sine), 32' to 2'. Hard sync, exponential
  or linear FM, ring modulation, and a third oscillator that can drop to LFO speed or let go of the keys.
- **A mixer that overloads.** Drive bends the sum before the filters. **Feedback** sends the output back in, with its own tone and
  phase. A red lamp shows when it starts to give.
- **A low-pass ladder and a high-pass**, both 24 dB per octave and both resonant. The low-pass has four circuits: a bending
  transistor-style ladder at 24 or 12 dB and a cleaner module at 24 or 12 dB. All four sing by themselves, in tune with the keys.
- **A coupler** that ties the two filters into a band-pass or a notch, 0.2 to 5 octaves wide.
- **The Carve**: a live picture of what the mixer makes and what the filters let through.
- **Three contours** (two ADSR, one AR), filter delay, single or multiple trigger, repeat from the LFO.
- **A patchbay you tap.** Eight sources by eight targets: tap a jack to plug it in, tap again to pull it out, as many as you like.
  Four knobs set how much, in either direction, one knob for two sources. **Classic** plugs a good starting patch, **Repatch** rolls
  a new one, **Clear** pulls everything. VCO 3 and noise run at audio rate into pitch, low-pass and level.
- **Four extra cables** on knobs (CABLES page), 11 sources to 11 targets, each with its own amount and lag.
- **Sample and hold**, an LFO that can follow the song, separate width modulation.
- **Eight steps, three rows.** Row A is pitch; rows B and C go wherever you like, including accent and the length of the step.
  Steps can play, slide, rest or be skipped. Also a latch and an arpeggiator up to four octaves.
- **Fourteen-band fixed filter bank, frequency shifter, tape echo, spring tank.**
- **Mono, Duo** (one oscillator set per hand), **Stack 4, Stack 8, Poly 4, Poly 6**.
- **72 programs**, matched in loudness (six short, percussive ones measure 3 to 13 dB lower).

## Status (honest)

- Tested on the MPC Key 61. The figures below were measured on a PC.
- PC measurements (`python tools/probe.py`): oscillators within 0.1 cent; aliasing at least 59 dB down at 1760 Hz; the 24 dB
  filters measure 23.6 dB per octave; self-oscillation within 27 cents of the knob; steps within 3 ms; identical sound at every
  block size; 300 random patches without a bad sample or a hanging note.
- **Processor**: six voices with sync, FM, both filters and every effect took about 3.4 % of one PC core; one voice about 1.2 %.
  There is no MPC figure yet. If a 32-bit MPC (Live, One, X, Force) struggles, use Poly 4 or switch off sync and FM.
- No real instrument was measured. The design is our own reading of the East Coast idea.
- The sequencer starts on the key you press and runs at the song's tempo. It does not wait for the bar line.
- It is an **instrument**, so it does not run on the MPC Sample. No MPE. There is no special window for the MPC desktop software.

## Pages

Every page is laid out in columns of four, top to bottom, like the MPC's Q-Links. Press a key again for its next page.

| Key | Pages |
|---|---|
| F1 | **LADDERZ**: the carve, voices, ladder, mixer, drive, glide, spring, volume |
| F2 | **OSC**, **MIX** (width, noise, ring, bias, feedback tone) |
| F3 | **FILTER**, **ENV** |
| F4 | **PATCH** (tap a jack to plug or unplug it), **CABLES**, **MOD** |
| F5 | **SEQ**, **STEPS 1-4**, **STEPS 5-8** |
| F6 | **FX**, **BANK**, **PLAY** |

**Start here:** hold a note, turn Cutoff, then Contour, then Emphasis, and watch the amber bars. Then raise Drive and Feedback
until the red lamp flickers.

## Programs (72)

Ladder Init, Three Rungs, Overload Bass, Round Tone, Rubber Step, Pedal Notes, Pick Bass, Low End Growl, Pillow Sub,
Bite the Cable, Slack Bass, Lucky Lead, Tall Square, Sync Tearer, Hollow Whistle, Fifth Avenue, Feedback Solo, Pinched
Reed, Eight Stack, Bent Nail, Two Hands Duo, Duo Sync Voice, Panel Brass, Soft Horns, Stab Section, Electric Clavier,
Tine Panel, Rock Organ, Plucked Wire, String Shelf, Bamboo Row, Bell Tower, Blue Enamel Pad, Slow Tide, Notch Walker,
Band of Glass, Twelve Windows, Rust and Velvet, Shifted Choir, Night Watch, Eight Step Run, Motorway at Night, Slide
Rule, Latched Machine, Climbing Rungs, Up and Down Stairs, Chord Conveyor, Uneven Clock, Pendulum Bells, Dice and
Wires, Tom Family, Kick Circuit, Snare Wires, Metal Hat, Ladder Blip, Wood Shop, Robot Thinking, Wind Tunnel, Barber
Drone, Engine Room, Radio Between, Spring Kicked, Falling Ladder, Repeat Trigger. On the patchbay: Pinboard Bass, Pressure Choir, Noise in the Reed, Eight Random Steps, Bent
Contour, Bell Through a Fence, Breathing Cabinet, Backward Brass.

## Install

1. Copy the folder `GreasyCratez - VST - Ladderz` into `VST2 Plugins` at the top of an MPC drive.
2. The MPC needs **MPC OS 3.10.1 or later**, with **Preferences → Enhancements (Beta) → Enable Enhancements** and **External
   Plugin Support** switched on.

## Build

```bash
python tools/build_all.py
```

Needs the MPC Plugin SDK two folders up (or `MPC_SDK`), Python with Pillow and NumPy, and zig. Blender is only needed to bake the
panels again (`tools/panel_paint.py`, then `tools/render_plates.py`).

## Changes

- 0.3.2: REPATCH on the PATCH page can now put pins in the first (Pitch) column too; before, it never did.
- 0.3.1: first public release. Fuller low end than the earlier test builds (the oscillators now start in step).

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf) ·
[Reddit u/GreasyCratez](https://www.reddit.com/user/GreasyCratez/),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez).

## Licence

MIT, Copyright (c) 2026 GreasyCratez. All code, pictures and programs are our own. Fonts: Barlow Semi Condensed and Titillium Web
(SIL Open Font License, texts in `tools/fonts`). Not connected to or endorsed by any maker of synthesizers.
