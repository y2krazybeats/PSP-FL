# Compatibility

## Consoles

| Model | Status | Notes |
|---|---|---|
| PSP-2000 (Slim) | Works | Built and tested on this one. |
| PSP-3000 (Brite) | Should work | Same 64 MB of memory as the 2000. Not tested yet. |
| PSP Go (N1000) | Should work | Install to internal storage or the Memory Stick Micro. Not tested yet. |
| PSP-1000 (Fat) | Works | Reported working smoothly by a user. It has 32 MB of memory instead of 64, so very big projects or sample sets may run out sooner. |
| PSP Street (E1000) | Should work | Same memory as the 3000. Not tested yet. |
| PS Vita 2000 (Slim) | Works | Runs through Adrenaline (PSP mode on a modded Vita), reported working great by a user. |
| PS Vita 1000 (OLED) / PS TV | Should work | Same Adrenaline setup as the 2000. Not tested yet. |
| PS Vita, native app (PSP-FL.vpk) | Beta | Its own Vita build: sharp 960x544 picture, touch screen, rear touch as L / R, Wi-Fi share. Not tested on hardware yet; USB mode isn't there (use VitaShell). |

"Not tested yet" means nobody has run it on that model yet. If you have one, please try it and open
an issue with how it went, even if it works.

## Firmware

PSP-FL needs custom firmware on 6.60 or 6.61.

| Firmware | Status |
|---|---|
| ARK-4 | Supported |
| PRO (PRO-C, PRO-C Infinity) | Supported |
| ME / LME | Should work, not tested |
| No custom firmware | Won't start |

**USB: add sounds** (connecting to a computer without quitting PSP-FL) uses a kernel bridge that
ARK-4 and PRO provide. On other firmware, quit PSP-FL and use the PSP's own Settings > USB
Connection instead. Everything else works the same.

## Emulators

| Emulator | Status | Notes |
|---|---|---|
| PPSSPP (Windows, Mac, Linux) | Runs | Good for trying it out. Timing and latency feel different from a real PSP. |
| PPSSPP (Android phones and handhelds) | Works | Reported running by a user on a dual-screen Android handheld. |
| PPSSPP (iOS) | Should run | Not tested yet. |
| PPSSPP (Nintendo Switch, Atmosphere) | Works | Found and tested by [@rximooo](https://www.instagram.com/rximooo/). See [INSTALL.md](INSTALL.md#nintendo-switch-ppsspp). L and R may need mapping in PPSSPP's controls. |

USB mode doesn't do anything in an emulator: put sounds straight into the `PSPFL` folder on your
computer.

## Songs from DS-FL

Songs are `.dsfl` files, the same format [DS-FL](https://github.com/y2krazybeats/DS-FL) uses, so
songs made on a DSi open on the PSP. Copy them into `PSP/GAME/PSPFL/projects`. If a song uses
samples, copy those into `samples` too. PSP-FL uses the built-in sounds for any samples it can't find
and tells you.

Going the other way, songs with more than 8 playlist tracks or 16 patterns open on DS-FL without the
extra ones.

## Sound files

| File | Works |
|---|---|
| WAV, 8 / 16 / 24 / 32-bit or 32 / 64-bit float, mono, stereo or more channels | Yes (16-bit loads fastest) |
| WAV with IMA or Microsoft ADPCM, A-law or u-law | Yes |
| FL Studio's own WAVs (stock and legacy packs, which are Ogg Vorbis inside) | Yes |
| OGG (Ogg Vorbis) | Yes |
| MP3 (also MP3 saved as .wav) | Yes (from v1.2). Encoder silence at the start is trimmed, so hits land on time |
| MIDI (`.mid`) | Yes, with SELECT > Import MIDI |
| M4A, FLAC | No: convert to WAV on your computer first |
