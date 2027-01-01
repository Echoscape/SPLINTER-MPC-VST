# SPLINTER for the MPC (standalone): build and use

This folder builds two things: the desktop plugin (JUCE, `CMakeLists.txt` + `Source/`) and the MPC plugin (MPC Plugin Builder SDK: `plugin.json`, `src/`, `skin/`, `skins/`). The MPC build uses its own copy of the engine in `src/core/`. It is the same framework-free code as `Source/core/`.

## Build for the MPC Live III

From the SDK folder (`mpc-plugin-builder-sdk-main`):

```
python tools/build.py plugins/splinter
```

* The first run fetches zig, which needs the internet once.
* The run builds the arm32 and arm64 binaries and assembles the folder **`ECHOSCAPE - VST - Splinter`**.
* Copy that folder into **`VST2 Plugins`** at the root of the MPC drive, then load Splinter as a plugin instrument on a track.

The touch UI in `skins/` is already built. `release.sh` redraws the pages of `skin/add_pages.py` and builds everything. Do not run `skin/build_skins.py`: it would overwrite retouched pages.

## Loops

* **Built-in loops:** each slot (Loop A–D Sound) can use one of the 26 built-ins.
* **LOAD page (F3):** opens any folder on any drive. WAV and MP3.
* **MY LOOPS and the sound knobs** list what is in these folders (sub-folders are fine), `Splinter Loops/` on any drive, the others on the drive Splinter is on:
  * `Splinter Loops/`
  * `Loops/`
  * `Samples/`
* **Sample pool:** the SDK gives plugins no direct access to the MPC's sample pool. To use a sample from your project, save or export it to a drive.
* **Analysis:** loops up to 30 s are used. Beats, BPM and key are detected as in the desktop version; the info line under each slot shows them.
* **Background work:** loading, analysis, slicing and ROLL run on a background thread, never in the audio thread.

## Playing

* **Pads:** pads from **C1 (36)** upward play the slices directly, in order across the loaded loops (pad bank A = the first 16 slices).
* **Sequence:** hold **C3 (60)** or higher to run the sequence, transposed by the note you hold. The sequence also runs whenever the MPC transport plays.
* **ROLL / RE-ROLL:** ROLL builds a new pattern. RE-ROLL keeps locked steps.

## PERFORM page (F1)

* **Loops A–D:**
  * the sound, its BPM and key;
  * an on/off switch;
  * a light that flashes when one of its slices plays.
* **Waveform** of the viewed loop. View Loop "Auto" follows the loop that is playing. Slice points and the playhead are drawn over it.
* **Sequence:** 32 steps, each showing its loop's letter, playing and locked. **Tap a step to select it.**
* **Step editor:** Q-Link 5 picks the step, then Slice (Q6), Loop (Q7), Ratchet (Q8) and Pitch (Q9). Split, Bus and Velocity are there too, with Step / Reverse / Lock switches. The STEP page (F5) also has Fade.
* **XY pad:**
  * The arrows under it choose what it moves. It starts with X = Bus A Cutoff, Y = Bus B Delay. Q-Links 1 and 2 are X and Y.
  * **Q-Link 3 = XY Strip:** one control that moves both. Press TOUCH STRIP until it shows Q-LINK, touch Q-Link 3, then slide.

## Other pages

| Key | Page |
|---|---|
| F2 | SEQ (feel, glitch, density, time mode, key) / SLICE (slice mode, loop sounds, view) |
| F3 | LOAD / LOOPS (on, gain, beats, pitch) |
| F4 | BUS A / BUS B |
| F5 | STEP |

## Presets

* **Factory presets:** 49; the first 12 are those of the desktop version. Each is a VST program, so the MPC's preset browser lists them.
* **`.splinter` files:** Splinter also reads files exported from the desktop version. Put them in `Splinter Presets/` at the drive root or in the plugin's `Content/Presets/`. Their embedded audio comes with them, and so do their sequence and settings.
* **Projects:** an MPC project saves the sequence, the settings, and any embedded audio. A file loaded from a drive is saved by its path. If its drive is away, the slot says so and the file is looked for every two seconds.

## Not ported from the desktop

* drag-pattern-to-DAW;
* the slice constellation;
* preset export (the MPC UI has no file dialogs).

## Tested (native build with the SDK's host_sim)

* **host_sim:** loads natively and as both ARM builds in an emulator, with 49 programs; timing, MPE and output checks pass. Its state round-trip reports a few differences in 1.2, because it also sets loop sounds that don't exist and presses the LOAD page's buttons at random. `tests/load_test.cpp` does that check with real values.
* **1.2:** `tests/load_test.cpp` covers the presets, the LOAD page, the XY pad and restoring projects.
* **Presets:** the first 12 factory presets render through the MPC wrapper with no NaN.
* **`.splinter` import:** settings, built-in and embedded loops, and the sequence all load. Embedded audio survives a project save/restore.
* **SDK validator:** clean. The only errors are the missing ARM binaries, which `build.py` makes.
