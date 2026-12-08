# Installing ELV8

ELV8 is a build-to-the-drop engine by McEastlandAudio. Risers, sweeps and a drum roll that land on the bar. It's an instrument: put it on a MIDI track and play it from your keys. It works in Ableton Live and most other music apps (VST3), in Logic and GarageBand on Mac (Audio Unit), and as its own app.

This copy of ELV8 isn't signed by Apple or Microsoft yet, so your computer will warn you once before it installs. The steps below get you past that.

## Mac (macOS 11 or later, Apple Silicon or Intel)

1. Double-click **ELV8-0.5.0-mac.pkg**. If you got a .zip, double-click it first to get the .pkg.
2. macOS says it can't check the file for malware. That's because it isn't signed yet. Click **Done** (or **OK**).
3. Open **System Settings > Privacy & Security**. Scroll down to the message about ELV8-0.5.0-mac.pkg and click **Open Anyway**. Enter your Mac password, then click **Open Anyway** again.
   - On macOS 14 (Sonoma) or older, you can instead right-click the .pkg, choose **Open**, then click **Open**.
4. Follow the installer. It installs:
   - **VST3:** for Ableton Live and most music apps
   - **Audio Unit:** for Logic and GarageBand
   - **ELV8 app:** runs on its own, in Applications

## Windows (10 or 11, 64-bit)

1. Double-click **ELV8-0.5.0-windows.exe**. If you got a .zip, right-click it, choose **Extract All**, then open the .exe inside.
   - Your web browser may warn about the download first. Choose **Keep** (in Edge, click **...** then **Keep**, then **Show more > Keep anyway**).
2. Windows shows **"Windows protected your PC"**. Click **More info**, then **Run anyway**.
3. Click **Yes** when Windows asks for permission, then follow the installer. The plugin goes to `C:\Program Files\Common Files\VST3`, the folder every music app checks.

## Turn it on in Ableton Live

1. Open Live's settings: **Live > Settings** on Mac, or **Options > Preferences** on Windows. Then go to **Plug-Ins**.
2. Turn on **Use VST3 Plug-in System Folders**, then click **Rescan**.
3. ELV8 is in the Browser under **Plug-Ins > VST3 > McEastlandAudio**, with the instruments. Drag it onto a MIDI track, or onto an empty spot to make one.

In Logic or GarageBand, make a Software Instrument track and pick ELV8 under **AU Instruments > McEastlandAudio**.

### Coming from ELV8 0.3 or older

ELV8 used to be an audio effect. Now it's an instrument, so your music app sees it as a new plugin:

- A set you saved with the old ELV8 on an audio track opens with ELV8 missing, and that track plays without it. Delete the missing device, add ELV8 on a MIDI track, and play it.
- Presets you saved with **SAVE** still load. They play their risers, sweeps, impact and drum roll the same as before.
- **TRACK MOTION** (filter, wash and pitch on your track) and the **SIDECHAIN** trigger are gone, because an instrument has no track coming into it. Your keys fire it now.
- The **GO** button, **GO KEY** and the riser **KEY** menu are gone too. The key you play sets the key.
- **GO** is still there as a parameter, for automation and MIDI learn. It builds in the last key you played.

## Your first build in Ableton

1. Drop ELV8 on a MIDI track, arm the track (or set its Monitor to **In**) and press play.
2. Pick **4** under LENGTH, then play any key four bars before your drop. The build rises in that key and lands right on the drop. Play **D** for a build in D, **F** for one in F. **PLAYING** shows the key.
3. You can also click a key on ELV8's own keyboard strip. A key pressed while a build is running stops it.
4. Turn on **KICK** and **SNARE** in the DRUM ROLL for a roll that speeds up into the drop, and pick a hit in **IMPACTS** for the drop itself.
5. Draw the notes into a MIDI clip and the build fires at the same spot, in the same key, every time you play the song.

Or open a preset like **Main Stage** and play a key.

## The FX row

The eight knobs along the bottom are effects on everything ELV8 plays: **CUTOFF**, **RESONANCE**, **CHORUS**, **FLANGER**, **DELAY**, **REVERB**, and under MOVEMENT, **WOBBLE** and **VIBRATO**. WOBBLE follows the LFO RATE in the SWEEPS panel. DELAY and REVERB ring out when you turn them down. With CUTOFF at 100% and the rest at 0, the FX are fully out of the way.

## Play it from a controller

The first eight knobs on most MIDI keyboards, including the Native Instruments S49, land on the FX row, numbered 1 to 8 on screen. To put a knob somewhere else, press **MIDI LEARN** in the FX row, click a control on screen, then turn a knob on your keyboard.

Click the ELV8 logo at the top left for the version and more on using a controller. Click anywhere or press Esc to close it.

## Updating

Install the new version the same way. It replaces the old one. If your music app was open, quit and reopen it.

## Uninstalling

- **Mac:** delete `ELV8.vst3` from `/Library/Audio/Plug-Ins/VST3`, `ELV8.component` from `/Library/Audio/Plug-Ins/Components`, and `ELV8.app` from Applications.
- **Windows:** **Settings > Apps > Installed apps > ELV8 > Uninstall**.

## Why the warnings?

Apple and Microsoft show these warnings for any app that isn't signed by a registered developer. Signing ELV8 would remove them:

- **Mac:** an Apple Developer Program membership ($99 a year) gives a Developer ID. ELV8's installer builder then signs it and has Apple check it ("notarization"), so it opens with a normal double-click.
- **Windows:** a code-signing certificate, bought each year from a certificate authority. Signed installers get a much milder warning, and the warning goes away once enough people have installed that version.
