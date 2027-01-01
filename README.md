# Splinter by ECHOSCAPE

Splinter: slice sequencer. Up to four loops (26 built-in ones, or any WAV or MP3 on your drives) are sliced, then ROLL builds new patterns that stay in time and in key. Per-step editing, two FX buses, plays .splinter presets from the desktop version.

![Splinter](previews/Splinter_PERFORM.png)

| | |
|---|---|
| ![LOAD](previews/Splinter_LOAD.png) | |
| ![SEQ](previews/Splinter_SEQ.png) | ![SLICE](previews/Splinter_SLICE.png) |
| ![LOOPS](previews/Splinter_LOOPS.png) | ![BUS_A](previews/Splinter_BUS_A.png) |
| ![BUS_B](previews/Splinter_BUS_B.png) | ![STEP](previews/Splinter_STEP.png) |
| ![PADS](previews/Splinter_PADS.png) | ![CABLES](previews/Splinter_CABLES.png) |

## New in 1.2

- **Presets in the MPC's preset browser.** All 49 (37 are new) show up there, and your own `.splinter` files too. Before, only "Init" did.
- **20 more built-in loops**, 26 in all: breaks, trap, house, techno, electro, garage, bass, acid, Rhodes, strings, bells, pads, voices.
  They share one key, so any of them fit together.
- **LOAD** (F3): pick a slot, then a loop, from the built-in ones, your loop folders, or any folder on any drive. WAV and MP3.
- **XY pad**: choose what left-right and up-down move, from 28 controls. Until you change it, it moves what it always did.
- **PERFORM** redrawn in the colours of the other pages, with bigger words, a name on every box and the loop's letter on every step.
- A project keeps its edits. The MPC touches a plugin's first parameter whenever it prepares it; in Splinter that is Preset, so the
  preset could load again over your changes.
- ROLL pitches loops that have notes by octaves only, so patterns stay in key.

## New in 1.1

- **PADS** (F6), for the MPCe pads of the MPC Live III and XL. Off until you switch it on, and the track's MPE must be on too.
  Each corner of a pad has a job: straight, roll, reverse, octave up, octave down, Bus A or Bus B. On the pads that play
  single slices (C1 and up) it changes that slice; on the pads that run the sequence (C3 and up) it changes every step.
  HIT keeps the corner you struck, SLIDE follows your finger.
- **CABLES** (F6 again): a mod matrix of six patch cables, from two LFOs, the sequence position, each slice hit, a random
  value per slice, the pads or the mod wheel, to volume, pitch, slice, chance, tighten, low cut and the two buses.
- With the pads off and no cable plugged in, 1.1 plays 1.0 projects exactly as before.
- The MPC is told about every value the plugin changes itself, so the screen follows.

## Downloads (MPC 1.2.0, Windows 1.0.0)

- [`ECHOSCAPE-Splinter-v1.2.0-MPC-Gen1.zip`](dist/ECHOSCAPE-Splinter-v1.2.0-MPC-Gen1.zip): MPC Live, Live II, One, One+, X, X SE, Key 61/37, Force (32-bit)
- [`ECHOSCAPE-Splinter-v1.2.0-MPC-Gen2.zip`](dist/ECHOSCAPE-Splinter-v1.2.0-MPC-Gen2.zip): MPC Live III, MPC XL and later (64-bit); effects also load on the MPC Sample
- [`ECHOSCAPE-Splinter-v1.0.0-Windows-CLAP.zip`](dist/ECHOSCAPE-Splinter-v1.0.0-Windows-CLAP.zip): Windows 64-bit CLAP
- [`ECHOSCAPE-Splinter-v1.0.0-Windows-VST3.zip`](dist/ECHOSCAPE-Splinter-v1.0.0-Windows-VST3.zip): Windows 64-bit VST3

The same zips can be attached to a GitHub release.

## Install on the MPC

Needs MPC OS 3.10.1 or later with External Plugin Support turned on:
Preferences > Enhancements (Beta) > Enable Enhancements and External Plugin Support.

  1. Unzip.
  2. Copy the folder "ECHOSCAPE - VST - Splinter" into a folder named "VST2 Plugins"
     at the top of your MPC's drive (internal drive, SD card or USB stick). Create the folder if needed.
  3. Restart the MPC, then load Splinter as a plugin instrument.

Each zip also has an INSTALL.txt.

## Source

MP3s are read with [dr_mp3](https://github.com/mackron/dr_libs) by David Reid (public domain or MIT-0), in `src/dr_mp3.h`.

Full MPC Plugin SDK project: `src/` (engine and plugin), `skin/` (skin builder), `skins/` (built skin), `ui.json`, `plugin.json`, plus the original notes in `PLUGIN-NOTES.md`. Build with `python3 tools/build.py "plugins/Splinter" --target all` from the SDK.

*Screens above are rendered with the MPC Plugin SDK previewer; XY pads and live meters are drawn by the MPC itself.*

---
ECHOSCAPE · [thumpermusic.us](https://www.thumpermusic.us) · [Bandcamp](https://thumper1.bandcamp.com/) · [Ko-fi](https://ko-fi.com/jamiestarrmusic)
