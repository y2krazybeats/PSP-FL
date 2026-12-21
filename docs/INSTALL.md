# Installing PSP-FL

This takes about five minutes if your PSP already runs homebrew.

## What you need

- **A PSP with custom firmware.** PSP-FL is homebrew, and an unmodded PSP won't start it. ARK-4 and
  PRO both work. If your PSP isn't modded yet, follow [psp.cfw.guide](https://psp.cfw.guide/) first,
  then come back here.
- **About 40 MB free on the Memory Stick.** The General MIDI sounds are a lot of small files, so they
  take more space than the download size suggests. Leave room for your own samples as well.
- **A way to get files onto the Memory Stick:** a USB cable (mini-USB for PSP-1000/2000/3000,
  the PSP Go cable for the Go) or a Memory Stick card reader.

### Is my PSP modded?

Go to Settings > System Settings > System Information. If the System Software line says something
like **6.61 ARK-4** or **6.61 PRO-C**, you're good. If it only says **6.61**, it isn't modded, or
the custom firmware isn't running right now. Some custom firmware installs are temporary, which means
you run their launcher again after every restart.

## Step 1: Download

1. Download [`PSP-FL-v1.0.0.zip`](https://github.com/y2krazybeats/PSP-FL/raw/main/builds/released/PSP-FL-v1.0.0.zip).
   Don't use the green "Code > Download ZIP" button, that's the source code for building it yourself.
2. Unzip it. You get a folder with a `PSP` folder and `HOW TO INSTALL.txt` inside.

## Step 2: Connect the Memory Stick

**With a USB cable:** turn on the PSP, plug it into your computer, then go to Settings > USB
Connection on the PSP. It shows up on your computer like a USB stick.

**With a card reader:** take the Memory Stick out of the PSP (turn it off first) and put it in the
reader.

## Step 3: Copy it over

Open the Memory Stick on your computer. You'll usually see a `PSP` folder there already.

Drag the `PSP` folder from the download onto the top of the Memory Stick. When your computer asks,
choose to **merge** the folders (Windows) or **Merge** (Mac). Don't choose Replace, which would wipe
your other games and saves.

When it's done, this file has to exist:

```
PSP/GAME/PSPFL/EBOOT.PBP
```

Watch out for an extra folder in between, like `PSP/GAME/PSP-FL-v1.0.0/PSP/GAME/PSPFL/`. That
happens when the whole unzipped folder gets copied instead of just the `PSP` folder inside it, and
the PSP won't find the game.

## Step 4: Disconnect and launch

1. **Eject the Memory Stick on your computer first** (Windows: Safely Remove; Mac: drag it to the
   trash/eject). Pulling the cable without ejecting can corrupt files.
2. Press ○ on the PSP to leave USB mode.
3. Go to Game > Memory Stick. PSP-FL is in the list with the orange icon. Press ✕ to start it.

The first start takes a few seconds while it loads the sounds.

## PSP Go

The Go works the same way, but games go on its internal storage or the Memory Stick Micro. Copy
the `PSP` folder to whichever one you use. PSP-FL saves your songs and finds your sounds next to the
app, wherever it's installed.

## PS Vita (Adrenaline)

PSP-FL runs on a modded Vita through Adrenaline, the PSP mode for the Vita.

1. Connect the Vita to your computer with VitaShell (USB or FTP).
2. Copy the `PSP` folder from the zip into `ux0:pspemu/`, so the app ends up in
   `ux0:pspemu/PSP/GAME/PSPFL/EBOOT.PBP`.
3. Start Adrenaline, then go to Game > Memory Stick and open PSP-FL.

Your sounds, songs and exports go in the same `PSPFL` folder inside `ux0:pspemu/PSP/GAME/`.

If USB keeps showing the wrong drive, use FTP instead: start VitaShell's FTP mode (SELECT), then
connect to the address it shows with an FTP app on your computer (Cyberduck, FileZilla or WinSCP)
and copy the folders over Wi-Fi.

## PS Vita (native app, beta)

The Vita also has its own version of PSP-FL (PSP-FL.vpk), made for the Vita's screen and touch.
You need a Vita that runs homebrew (HENkaku / Ensō) with VitaShell.

1. Copy `PSP-FL.vpk` to the Vita (USB or FTP in VitaShell), for example to `ux0:data/`.
2. In VitaShell, open the .vpk and choose Install.
3. Start PSP-FL from the home screen. The first start copies the sounds to `ux0:data/PSPFL`, which
   takes a minute.

Your songs, samples, kits and exports live in `ux0:data/PSPFL` (same folders as on the PSP).

Touch: tap the window buttons, steps, notes and clips; drag notes and clips to move them; double-tap a
note or clip to delete it; drag a knob up or down. The rear touch pad works as L (left half) and R
(right half), so you can hold it while you use the stick or buttons.

## Nintendo Switch (PPSSPP)

Found and tested by [@rximooo](https://www.instagram.com/rximooo/). You need a Switch running
Atmosphere custom firmware.

1. Download PPSSPP for Switch from the [PPSSPP website](https://www.ppsspp.org/download/) and put it on
   the SD card like any other homebrew. Start it once to check it works, then turn the Switch off.
2. Put the SD card in your computer and open `switch/ppsspp/config/ppsspp/PSP/GAME/` (make the
   `GAME` folder if it isn't there).
3. Copy the `PSPFL` folder from the zip (`PSP/GAME/PSPFL`) into it.
4. Start PPSSPP. PSP-FL is in the Games tab.

The usual "make a roms folder" way of adding PSP games doesn't work for homebrew like PSP-FL; use the
folder above.

If L and R don't respond, map them in PPSSPP's Settings > Controls > Control mapping, or turn on
the touch screen controls (tap the screen) and use the on-screen L and R.

## PPSSPP (emulator)

1. Unzip the download.
2. In PPSSPP, use Load... and open `PSP/GAME/PSPFL/EBOOT.PBP`.

   Or copy the `PSP/GAME/PSPFL` folder into PPSSPP's own memstick folder, under `PSP/GAME/`. On
   Windows that's usually `Documents/PPSSPP/PSP/GAME/`. Then it shows up in PPSSPP's Games tab.

Your songs and exports go in the `PSPFL` folder you opened it from.

## Updating

Download the new zip and copy its `PSP` folder over the old one, the same way as above. Say yes when
it asks to replace files. Your songs (`projects`), samples, kits and exports are left alone.

## Adding your own sounds

1. Start PSP-FL and press SELECT > USB: add sounds, then plug the PSP into your computer.
   (Or use the PSP's Settings > USB Connection with PSP-FL closed.)
2. Copy your files into these folders in `PSP/GAME/PSPFL/`:

   | What | Folder |
   |---|---|
   | WAV samples | `samples` |
   | Drum kits (one folder per kit) | `kits` |
   | MIDI files | `midi` |

3. Eject on the computer, then press ○ on the PSP.

New sounds show up at the top of the Browser under Recently added. PSP-FL reads WAV files only, so
convert MP3s to WAV first.

## Something went wrong?

| What happens | Fix |
|---|---|
| PSP-FL isn't in Game > Memory Stick | Check the path is exactly `PSP/GAME/PSPFL/EBOOT.PBP`, with no extra folder in between. |
| "The game could not be started" (80020148 or similar) | Your custom firmware isn't running. Run its launcher again, then try. |
| It starts, but the screen stays black or it freezes on loading | Re-copy the whole `PSP` folder from the zip; a file probably didn't copy over. If it keeps happening, open an issue (see below). |
| No sound from some instruments | The `rompler` or `kit` folder is missing in `PSP/GAME/PSPFL`. Re-copy the `PSP` folder from the zip. |
| USB: add sounds doesn't connect | USB mode needs ARK-4 or PRO. Use the PSP's own Settings > USB Connection instead. |
| Settings got messed up | Hold L + R while PSP-FL starts to reset them. |

If none of that helps, [open an issue](../../../issues) with your PSP model, your firmware (from
System Information), what happened, and the `boot_log.txt` file from `PSP/GAME/PSPFL`.

See [COMPATIBILITY.md](COMPATIBILITY.md) for which PSPs and emulators PSP-FL runs on.
