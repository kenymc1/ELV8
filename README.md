# ELV8

**Build to the drop.** ELV8 by McEastlandAudio is an instrument that plays risers, sweeps and a drum roll from your keys, locks it all to your song, and lands every build right on the bar.

![ELV8 0.5.0](docs/screenshots/elv8-0.5.0.png)

![ELV8's MANUAL drum roll: kick and snare split into 1/4, 1/8, 1/16 and 1/32 blocks on the timeline](docs/screenshots/elv8-manual-roll.png)

- **KEYS (new in 0.4):** ELV8 sits on a MIDI track and your keys play it. Every key starts a build in its own key: play D for a build in D, F for one in F. **PLAYING** shows the key. Click a key on ELV8's own 3-octave strip to do the same. A key pressed while a build is running stops it. **ON BAR** waits for the next bar line.
- **THE BUILD:** it lands on the drop after **LENGTH** bars (1, 2, 4, 8 or 16), shaped by **CURVE** (Linear, Exp or S-Curve). **LOOP** keeps building, drop after drop.
- **FALL:** a build in reverse. The impact hits first, then everything falls away, for coming out of a drop.
- **RISERS:** 24 sounds, up to 3 layers at once, each with its own level. **ON** switches them all off and back on without losing your layers. They rise from the key you play and climb in whole octaves. New in 0.4: Reese Rise, Wobble Rise, Arp Rise, Stab Roll, Vowel Rise, Tape Spin-Up, Crush Rise and String Swell.
- **SWEEPS:** 18 whooshes, up to 3 layers, each with a level. **ON** switches them all off and on. Drag a sweep's bar past the drop to have it fall away after the hit. New in 0.4: Tape Stop, Jet Flyby, Filter Fall, Space Pass, Echo Fall and Rumble Down.
- **LFO (in SWEEPS):** a tempo-synced wobble on the sweeps, 1/4 to 1/32, in Sine, Square or Saw. **DEPTH**, and **GROWS** to make it swell into the drop. Its RATE also sets the speed of the FX row's WOBBLE.
- **THE EVENT WINDOW:** every riser, sweep and drum has its own bar under the curve. Drag a bar to slide it, drag either end to change where it comes in and stops, hold Shift for fine moves, and double-click to fill the whole build. A riser rises over its own bar, so a short one rises faster.
- **IMPACTS:** Sub Boom, Crash, Glitch or Big Hit on the drop, with **LEVEL** and **TAIL**, which lets the risers ring on.
- **DRUM ROLL:** a kick and a snare that speed up with your song, from 1/4 notes to 1/32, and cut clean on the drop. Four sounds each, with level, tone and rate, or **SAMPLE** to play your own: press **LOAD** or drop a WAV, AIFF, FLAC, OGG or MP3 on the kick or snare side (up to 4 seconds). It's saved inside your set, and **X** takes it out again. **THE ROLL** sets STEPS or SMOOTH and a filter that opens.
- **PITCH UP (new in 0.5):** the kick and the snare can each climb in pitch with the risers. Switch on **PITCH ↑** under a drum and set **UP TO**, from +1 to +12 semitones (an octave). The drum climbs on the build's **CURVE**, the same as the risers, and peaks right on the drop; in a FALL it starts high and drops away. It works on your own samples too. **PITCH STEPS** in THE ROLL picks **IN TUNE** (whole semitones, so every hit sits on a note) or **FREE** (a smooth glide). The timeline shows each drum's climb and how far it goes. Sets and presets from 0.4 with the old ROLL PITCH knob open with PITCH UP on both drums at the same amount, gliding.
- **MANUAL DRUM ROLL (new in 0.3):** set **SPEED** to **MANUAL** in the drum roll panel and you set the roll yourself, right on the timeline. The KICK and SNARE bars each split into four rate blocks, 1/4, 1/8, 1/16 and 1/32 to start with:
  - **Click a block** to change its rate: 1/4, 1/8, 1/16, 1/32, then back to 1/4. Right-click for the list, to spread the blocks evenly over the bar, or to go back to AUTO.
  - **Drag the line between two blocks** to set where the next rate takes over. Lines snap to the beat; hold Shift for fine moves. While you drag, it shows the rate and the bar it starts on.
  - **Drag the bar** to move the roll with its blocks, or drag either end to change where the drum comes in and stops, the same as AUTO.
  - Every hit lands on your song's grid, so a block can go slower as well as faster, and a rate that starts between two grid lines waits for its next one.
  - **AUTO** is still there and plays exactly as before. Switch back any time: your blocks are kept, and saved with your set, presets and snapshots.
- **FX (new in 0.4):** eight knobs on everything ELV8 plays: **CUTOFF**, **RESONANCE**, **CHORUS**, **FLANGER**, **DELAY** (dotted 1/8 ping-pong), **REVERB**, and under MOVEMENT, **WOBBLE** and **VIBRATO**. DELAY and REVERB ring out when you turn them down. At rest (CUTOFF 100%, the rest at 0) they're fully out of the way.
- **OUTPUT:** how loud ELV8 plays, everything together.

VST3 and standalone on Mac and Windows, Audio Unit on Mac. It's an instrument (0.1 to 0.3 were an audio effect with TRACK MOTION and a sidechain trigger; those went when it became an instrument, along with the GO button and the riser KEY menu, and hosts see 0.4 as a new plugin). Every control can be automated.

## Hands on

- **CONTROLLER:** the first eight controls are the FX row, numbered 1 to 8 on screen, so they land on the knobs of any keyboard that maps a plugin's first eight, like the Native Instruments S49.
- **MIDI LEARN:** press MIDI LEARN (in the FX row) or MIDI, touch a control, turn a knob. Or right-click any control. The drum roll can be learned the same way.
- **RANDOMISE:** a fresh build in one press. Lock the parts you like and they stay put.

## Presets, snapshots, undo

19 factory presets in five banks:

- **EDM:** Init, Main Stage, Snare Climb, Festival Lift, Big Room Roll, Progressive Climb
- **HOUSE:** Club Riser, Clap Build, Deep Lift, Disco Filter
- **TRAP:** Trap Snare Rush, 808 Lift, Hat Stutter
- **CINEMATIC:** Trailer Rise, Storm Front, Tension Pull
- **FALLS:** Drop Out, Slow Fade, Roll Down

Save your own with SAVE, flip between four snapshots A to D, and step back with UNDO and REDO. Presets leave the key you last played and your output alone, and your own kick and snare stay loaded.

## Building

Needs CMake 3.22+ and a C++20 compiler. JUCE 8.0.10 is downloaded automatically (or pass `-DJUCE_SOURCE_DIR=/path/to/JUCE`).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Tests:

- `Elv8DspTests`: the engine. Builds land on the bar at any block size and sample rate, every riser, sweep and impact plays, the FX row (each knob heard, bit-exact out of the way at rest, DELAY and REVERB ring out, nothing blows up with all eight up), the drum roll speeds up on the grid and stops dead on the drop, bars you drag, the MANUAL roll's blocks (each rate where it sits, on the grid, with LOOP and FALL, and AUTO untouched by them), your own kick and snare, the riser key, risers and sweeps on and off, opening 0.1 sessions, FALL, triggers, the LFO and mono.
- `Elv8HostTest path/to/ELV8.vst3`: loads the VST3 the way a DAW does (an instrument, no audio in), builds at three sample rates with automation, fires it from keys in different octaves (each sets the risers' key), checks the first eight parameters are the FX row, plays every preset, saves and reloads (your own kick included), opens a set from ELV8 0.1 and one from 0.2 (its roll stays AUTO), keeps a MANUAL set's blocks, and opens the screen.
- `Elv8TimelineTest` (Linux): drags and clicks the MANUAL roll's blocks in the event window: lines move and stop at their neighbours, a click changes a rate, a double-click doesn't, moving the bar takes its blocks along.
- `Elv8UiPreview path/to/ELV8.vst3 [seconds] [width] ["Param Name=0..1" ...] [go=seconds]`: opens the screen, playing.

Installers are built on GitHub Actions: every push runs the Linux build and tests; press **Run workflow** on the Actions tab for the Mac .pkg and Windows .exe. See INSTALL.md for installing.
