# Installing ELV8

ELV8 is a build-to-the-drop engine by McEastlandAudio. Risers, sweeps and a drum roll that land on the bar. It's an audio effect. It works in Ableton Live and most other music apps (VST3), in Logic and GarageBand on Mac (Audio Unit), and as its own app.

This copy of ELV8 isn't signed by Apple or Microsoft yet, so your computer will warn you once before it installs. The steps below get you past that.

## Mac (macOS 11 or later, Apple Silicon or Intel)

1. Double-click **ELV8-0.3.0-mac.pkg**. If you got a .zip, double-click it first to get the .pkg.
2. macOS says it can't check the file for malware. That's because it isn't signed yet. Click **Done** (or **OK**).
3. Open **System Settings > Privacy & Security**. Scroll down to the message about ELV8-0.3.0-mac.pkg and click **Open Anyway**. Enter your Mac password, then click **Open Anyway** again.
   - On macOS 14 (Sonoma) or older, you can instead right-click the .pkg, choose **Open**, then click **Open**.
4. Follow the installer. It installs:
   - **VST3:** for Ableton Live and most music apps
   - **Audio Unit:** for Logic and GarageBand
   - **ELV8 app:** runs on its own, in Applications

The first time you open the ELV8 app, macOS asks to use the microphone. Say **OK**, because the app plays builds over whatever comes in through your audio input.

## Windows (10 or 11, 64-bit)

1. Double-click **ELV8-0.3.0-windows.exe**. If you got a .zip, right-click it, choose **Extract All**, then open the .exe inside.
   - Your web browser may warn about the download first. Choose **Keep** (in Edge, click **...** then **Keep**, then **Show more > Keep anyway**).
2. Windows shows **"Windows protected your PC"**. Click **More info**, then **Run anyway**.
3. Click **Yes** when Windows asks for permission, then follow the installer. The plugin goes to `C:\Program Files\Common Files\VST3`, the folder every music app checks.

## Turn it on in Ableton Live

1. Open Live's settings: **Live > Settings** on Mac, or **Options > Preferences** on Windows. Then go to **Plug-Ins**.
2. Turn on **Use VST3 Plug-in System Folders**, then click **Rescan**.
3. ELV8 is in the Browser under **Plug-Ins > VST3 > McEastlandAudio**. It's an effect, so drag it onto an audio track, a return track, or your master.

In Logic or GarageBand, ELV8 is under **Audio FX > Audio Units > McEastlandAudio**.

## Your first build in Ableton

1. Put ELV8 on your master or a group, and press play.
2. Pick **4** under LENGTH, then press **GO** four bars before your drop. The build lands right on it.
3. Turn on **KICK** and **SNARE** in the DRUM ROLL for a roll that speeds up into the drop.
4. Want a key to fire it? Set TRIGGER to **MIDI NOTE**. Make a MIDI track, set its **MIDI To** to the track ELV8 is on (pick ELV8 in the second box), arm it and hit **C1**.

Or open a preset like **Main Stage** and press GO.

## Play it from a controller

Click the ELV8 logo at the top left to see the version and how to use ELV8 with a MIDI controller: which eight controls its knobs land on, and how MIDI learn works. Click anywhere or press Esc to close it.

## Updating

Install the new version the same way. It replaces the old one. If your music app was open, quit and reopen it.

## Uninstalling

- **Mac:** delete `ELV8.vst3` from `/Library/Audio/Plug-Ins/VST3`, `ELV8.component` from `/Library/Audio/Plug-Ins/Components`, and `ELV8.app` from Applications.
- **Windows:** **Settings > Apps > Installed apps > ELV8 > Uninstall**.

## Why the warnings?

Apple and Microsoft show these warnings for any app that isn't signed by a registered developer. Signing ELV8 would remove them:

- **Mac:** an Apple Developer Program membership ($99 a year) gives a Developer ID. ELV8's installer builder then signs it and has Apple check it ("notarization"), so it opens with a normal double-click.
- **Windows:** a code-signing certificate, bought each year from a certificate authority. Signed installers get a much milder warning, and the warning goes away once enough people have installed that version.
