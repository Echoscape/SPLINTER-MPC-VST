#!/usr/bin/env python3
"""Splits the finished build into one zip per MPC generation, in dist/."""
import json, os, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAME = "ECHOSCAPE - VST - Splinter"
BUILD, OUT = os.path.join(ROOT, "build", NAME), os.path.join(ROOT, "dist")
GENERATIONS = {
    "Gen1": ("arm32", "file64", "MPC Live, Live II, One, One+, X, X SE, Key 61, Key 37 and Force (32-bit)"),
    "Gen2": ("arm64", "file32", "MPC Live III, MPC XL and later 64-bit MPCs"),
}
INSTALL = """ECHOSCAPE Splinter {version} - MPC standalone, {gen}
============================================================

For: {models}

Needs MPC OS 3.10.1 or later with External Plugin Support turned on:
  Preferences > Enhancements (Beta) > Enable Enhancements and External Plugin Support.

Install
  1. Unzip.
  2. Copy the folder "{name}" into a folder named "VST2 Plugins"
     at the top of your MPC's drive (internal drive, SD card or USB stick). Create the folder if needed.
     Updating? Delete the old "{name}" folder first.
  3. Restart the MPC, then load Splinter as a plugin instrument.

Play
  PERFORM  ROLL builds a new pattern, RE-ROLL changes the current one. Pads from C3 (note 60) up run the sequence,
           pads from note 36 to 59 play single slices. The sequence also follows the MPC's play button.
           The arrows at the top step through the presets; the MPC's own preset browser lists them too.
           XY pad: the arrows under it choose what left-right and up-down move, from 28 controls.
  LOAD     Tap a slot (A to D), then tap a loop: BUILT-IN has 26, MY LOOPS shows your loop folders, DRIVES opens any
           folder on any drive. WAV and MP3, the first 30 seconds. HEAR IT plays each loop once as you pick it.
           MY LOOPS: a folder named "Splinter Loops" at the top of any drive, and "Loops" and "Samples" on the
           drive Splinter is on. A project keeps the file's place, not a copy, so keep the file where it is.
  PADS     For MPCe pads (MPC Live III and XL). Switch MPCe PADS on, and turn MPE on for the track too. The corner
           you strike plays the slice straight, rolled, reversed or an octave up. On a pad that runs the sequence it
           does so to every step. Double-tap a corner to give it another job. HIT keeps the corner you struck,
           SLIDE follows your finger.
  CABLES   Press the PADS key again. The mod matrix: double-tap the left square to choose what moves, double-tap the
           right square to choose what it moves, then drag the cable to set how much. Everything can be automated.
  Other pages: SEQ and SLICE, LOOPS (press the LOAD key again), BUS A and BUS B, STEP.

ECHOSCAPE - https://www.thumpermusic.us
"""

version = json.load(open(os.path.join(BUILD, "plugin.json")))["version"]
for gen, (arch, drop, models) in GENERATIONS.items():
    path = os.path.join(OUT, "ECHOSCAPE-Splinter-v%s-MPC-%s.zip" % (version, gen))
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for folder, _, files in os.walk(BUILD):
            for f in sorted(files):
                full = os.path.join(folder, f)
                rel = os.path.join(NAME, os.path.relpath(full, BUILD))
                if f.endswith(".so") and arch not in f:
                    continue
                if rel == os.path.join(NAME, "plugin.json"):
                    info = json.load(open(full))
                    info.pop(drop, None)
                    z.writestr(rel, json.dumps(info, indent=2))
                else:
                    z.write(full, rel)
        z.writestr("INSTALL.txt", INSTALL.format(version=version, gen=gen, models=models, name=NAME))
    print(os.path.basename(path), "%.1f MB" % (os.path.getsize(path) / 1e6))
