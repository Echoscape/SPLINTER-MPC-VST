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

The touch UI in `skins/` is already built. Only re-run `python plugins/splinter/skin/build_skins.py --sdk .` if you change the parameters, and run `python tools/build.py plugins/splinter --target native` before it.

## Loops

* **Built-in loops:** each slot (Loop A–D Sound) can use one of the 6 built-ins: Neon Break, Prism Keys, Halo Vox, Riot Bass, Glass Arp, Dust Groove.
* **Your own WAVs:** Splinter also lists any WAV in these folders at the root of an MPC drive (sub-folders are fine):
  * `Splinter Loops/`
  * `Loops/`
  * `Samples/`
* **Sample pool:** the SDK gives plugins no direct access to the MPC's sample pool. To use a sample from your project, save or export it to one of those folders.
* **Analysis:** loops up to 30 s are used. Beats, BPM and key are detected as in the desktop version; the info line under each slot shows them.
* **Background work:** loading, analysis, slicing and ROLL run on a background thread, never in the audio thread.

## Playing

* **Pads:** pads from **C1 (36)** upward play the slices directly, in order across the loaded loops (pad bank A = the first 16 slices).
* **Sequence:** hold **C3 (60)** or higher to run the sequence, transposed by the note you hold. The sequence also runs whenever the MPC transport plays.
* **ROLL / RE-ROLL:** ROLL builds a new pattern. RE-ROLL keeps locked steps.

## PERFORM page (F1)

* **Loops A–D:**
  * the sound and its info (beats, BPM, key, slices);
  * an on/off switch;
  * a light that flashes when one of its slices plays.
* **Waveform** of the viewed loop. View Loop "Auto" follows the loop that is playing. Slice points and the playhead are drawn over it.
* **Sequence:** 32 steps, each showing on, playing and locked. **Tap a step to select it.**
* **Step editor:** Q-Link 5 picks the step, then Slice (Q6), Loop (Q7), Ratchet (Q8) and Pitch (Q9). Split and Bus are shown too, with On / Rev / Lock switches. The STEP page (F5) has everything, including Fade and Velocity.
* **XY pad:**
  * X = Bus A Cutoff (Q-Link 1), Y = Bus B Delay (Q-Link 2).
  * **Q-Link 3 = XY Strip:** one control that moves both. Press TOUCH STRIP until it shows Q-LINK, touch Q-Link 3, then slide.

## Other pages

| Key | Page |
|---|---|
| F2 | SEQ (feel, glitch, density, time mode, key) / SLICE (slice mode, loop sounds, view) |
| F3 | LOOPS (on, gain, beats, pitch) |
| F4 | BUS A / BUS B |
| F5 | STEP |

## Presets

* **Factory presets:** the 12 from the desktop version.
* **`.splinter` files:** Splinter also reads files exported from the desktop version. Put them in `Splinter Presets/` at the drive root or in the plugin's `Content/Presets/`. Their embedded audio comes with them, and so do their sequence and settings.
* **Projects:** an MPC project saves the sequence, the settings, and any embedded audio. A WAV loaded from the drive is saved by its file path.

## Not ported from the desktop

* drag-pattern-to-DAW;
* the slice constellation;
* preset export (the MPC UI has no file dialogs).

## Tested (native build with the SDK's host_sim)

* **host_sim:** 18/18 checks pass across 7 seeds, and again at 48 kHz with 64-sample blocks. The state round-trip passes. The one warning is expected: with the transport playing, the sequence keeps running after all-notes-off.
* **Presets:** all 12 factory presets render through the MPC wrapper with no NaN.
* **`.splinter` import:** settings, built-in and embedded loops, and the sequence all load. Embedded audio survives a project save/restore.
* **SDK validator:** clean. The only errors are the missing ARM binaries, which `build.py` makes.
