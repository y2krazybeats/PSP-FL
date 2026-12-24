# PSP-FL

A beat maker for the Sony PSP. Channel rack, piano roll, playlist, mixer, a wavetable synth, the
General MIDI sounds and my drum kits, all on a handheld from 2004. It runs as homebrew from the
PSP's own Game menu.

It's the PSP version of [DS-FL](https://github.com/y2krazybeats/DS-FL), built on the same engine,
with a bigger screen and an interface laid out like FL Studio's. It's inspired by FL Studio, but it
isn't affiliated with or endorsed by Image-Line.

## Download

Get the latest version from the **[Releases page](https://github.com/y2krazybeats/PSP-FL/releases/latest)**:

| You have | Download |
|---|---|
| PSP, first time | [`PSP-FL-v1.1.0-PSP.zip`](https://github.com/y2krazybeats/PSP-FL/releases/download/v1.1.0/PSP-FL-v1.1.0-PSP.zip) |
| PSP, updating | [`PSP-FL-v1.1.0-PSP-update.zip`](https://github.com/y2krazybeats/PSP-FL/releases/download/v1.1.0/PSP-FL-v1.1.0-PSP-update.zip) (just the app, keeps your songs and kits) |
| PS Vita | [`PSP-FL-v1.1.0-PSVita.vpk`](https://github.com/y2krazybeats/PSP-FL/releases/download/v1.1.0/PSP-FL-v1.1.0-PSVita.vpk) |

The full PSP zip has a `PSP` folder that goes on your Memory Stick (the app, three drum kits, the
General MIDI sounds and empty folders for your own stuff) and a `HOW TO INSTALL.txt` with the same
steps as below.

## Install

The full step-by-step guide, with where every file goes and fixes for common problems, is in
[docs/INSTALL.md](docs/INSTALL.md). The short version:

You need a PSP that runs homebrew, which means custom firmware like ARK-4 or PRO. If yours doesn't
yet, [the PSP guide on cfw.guide](https://psp.cfw.guide/) walks you through it. You also need about
40 MB free on the Memory Stick. The General MIDI bank is a lot of small files, so it takes more
space than you'd expect. Leave room for your own sounds too.

1. Unzip `PSP-FL-v1.1.0-PSP.zip`.
2. Connect the PSP to your PC (Settings > USB Connection) or put the Memory Stick in a card reader.
3. Copy the `PSP` folder to the top of the Memory Stick. If it asks, merge it with the `PSP` folder
   that's already there. PSP-FL ends up in `PSP/GAME/PSPFL`.
4. On the PSP, go to Game > Memory Stick and start PSP-FL.

Updating: copy `EBOOT.PBP` from the update zip into `PSP/GAME/PSPFL` and replace the old one. That's
the only file it changes, so your songs, samples and kits don't get touched. Copying the full zip's
`PSP` folder over the old one works too.

On PS Vita: copy the .vpk to `ux0:` and install it with VitaShell, then open PSP-FL from the home
screen. Your stuff lives in `ux0:data/PSPFL`, and the app also reads the kits, samples and songs of
the PSP version inside Adrenaline, so there's nothing to copy.

## Where it runs

| Console or emulator | How well |
|---|---|
| PSP-2000 | Works. This is what it was built and tested on. |
| PSP-3000, PSP Go, PSP Street | Should work. Not tested yet. |
| PSP-1000 | Works, reported by a user. It has half the memory of later models, so very big projects or sample sets may hit the limit sooner. |
| PS Vita (Adrenaline) | Works on the PS Vita 2000 (Slim), reported by a user. |
| PS Vita (native .vpk, beta) | Full-screen 960x544, touch screen to tap and drag, rear touch works as L (left half) and R (right half) - Settings > Touch turns front or back on/off. Reads your Adrenaline PSP-FL folder too. |
| PPSSPP | Runs, including on Android handhelds (reported by a user on a dual-screen Android handheld). Good for trying it out before you copy it to a PSP. |
| Nintendo Switch (PPSSPP) | Works on a Switch with Atmosphere, found by [@rximooo](https://www.instagram.com/rximooo/). Steps in [docs/INSTALL.md](docs/INSTALL.md#nintendo-switch-ppsspp). |

It needs custom firmware (ARK-4 or PRO). Firmware, emulator and file-format details are in
[docs/COMPATIBILITY.md](docs/COMPATIBILITY.md). If you try it on something that isn't tested yet,
tell us how it went in an issue.

## Buttons

| Button | What it does |
|---|---|
| L / R (tap) | Previous / next window: Browser, Channel rack, Piano roll, Playlist, Mixer |
| □ | Play / stop |
| START | Pattern or song mode |
| SELECT | Menu: new, open, save, export WAV, import MIDI, USB, tempo, swing, Gross Beef, settings, themes, help |
| L + ○ / R + ○ | Undo / redo |
| R + analog stick | Box-select notes (piano roll) or clips (playlist) |
| L + □ / R + □ | Duplicate the selection after itself / paste |
| △ | Options for whatever is under the cursor |
| Analog stick | Turns the knob or value under the cursor |

SELECT > How to use PSP-FL has a page of buttons for every window.

## What you can make beats with

| Instrument | What it does |
|---|---|
| Sampler | Plays any WAV or OGG. One-shots, or Slyce-X (auto by hits, or 4 / 8 / 16 / 32 even slices) that puts a loop's slices across the keys. Reverse flips it. |
| Citrus | Two oscillators, a filter and an envelope, with presets for leads, pads, keys, plucks and basses. |
| Wave Draw | Draw one cycle of a waveform and play it. |
| General MIDI | All 128 General MIDI sounds (from TimGM6mb). Comes in the zip. |
| Syrum | A wavetable synth with its own full-screen editor (OSC, MOD, FX, VOICE) and 87 presets sorted by type. Load your own Serum wavetables into it. |
| Quadrosphere | Four stacked layers (waves, wavetables, choir, organ, bell, tine, air) for big pads, keys, bells, plucks and lofi sounds, with motion, lofi, noise and brightness. 55 presets in 13 categories. |

## The windows

- **Browser:** your samples, the drum kits, the built-in drums, instruments and presets. WAVs play
  as soon as you stop on them. ✕ loads a sound in a new channel and △ on a kit folder loads the whole
  kit onto the right channels.
- **Channel rack:** steps for every channel, hi-hat rolls (R + ✕ on a step), velocity and pitch per
  step, pattern length and tempo. △ on a channel opens its settings, colour and name. L + □ fills
  the channel's steps (every 4, press again for 2, again for 8) and R + □ clears them. With L + R
  held: □ clones the pattern, △ duplicates the channel, ○ mutes it, ✕ solos it, ←→ shifts its
  steps and ↑↓ turns every step's velocity up or down.
- **Piano roll:** notes, chords with the chord stamp, slides for 808 glides, ghost notes from the
  other channels. L + ←→ changes the snap and L + ✕ turns snap off, so you can slide notes off the
  grid for a looser feel. Select a box of notes with R + stick (add L for every key, like dragging the
  time ruler), move them with R + d-pad, duplicate with L + □ (FL's Ctrl+B), paste with R + □, make
  them legato with L + △ (Ctrl+L), cut a note at the cursor with R + △, and zoom with L + stick.
  ✕ on a note copies its length for the next note (or hold ✕, in Settings).
- **Playlist:** 16 tracks and up to 256 bars. Clips show their pattern's colour and notes, tracks
  can be muted, and automation clips draw volume, pan, filter and send curves. The same select,
  move, duplicate and paste tools as the piano roll, R + ✕ cuts a clip in two, L + ←→ makes a clip
  shorter or longer, and L + stick zooms. △ on a WAV in the Browser drops it in as an audio clip.
- **Mixer:** 16 inserts and a master (8 on screen, ←→ scrolls). Each insert has EQ, delay and reverb sends and ducking; the master
  has a soft clipper, delay and reverb.
- **Gross Beef** on the master or on up to 4 mixer inserts (L + △ on an insert) - our take on FL's Gross Beat: TIME and VOLUME slots, a 1-bar
  envelope you can edit, MIX and SMOOTH. Half-speed slots: 1/2 Speed (a bar), 1/2 Spd 2 Bt and
  1/2 Spd 1 Bt (restart every 2 beats or every beat), plus 3/4 Speed and 1/4 Speed.
  In the playlist, L + △ puts a TIME slot on just one bar.

## Getting your sounds on it

Easiest: in PSP-FL press SELECT > USB: add sounds. Plug the PSP into your PC and it shows up as a
drive, without quitting PSP-FL. WAVs go in `PSP/GAME/PSPFL/samples`, drum kit folders in
`PSP/GAME/PSPFL/kits` and MIDI files in `PSP/GAME/PSPFL/midi`. Eject the PSP on the PC, press ○, and
your new sounds are at the top of the browser under Recently added.

USB mode needs PRO or ARK custom firmware. If it doesn't start, quit PSP-FL and use the PSP's own
Settings > USB Connection instead, same folders.

PSP-FL opens just about any WAV: 8 to 32-bit, float, ADPCM, and FL Studio's own stock and legacy
sounds (those are Ogg Vorbis inside a WAV). OGG files work too. Convert MP3s to WAV on your PC first.
16-bit WAVs load fastest.

Kits work the same as on DS-FL: drop a kit folder into `kits/` as you downloaded it, and PSP-FL finds
the kick, 808, snare, clap, hats and perc by their names. A `kit.txt` lets you pick the sounds and
their order yourself:

```
01 Kick.wav|Kick|0
02 808.wav|808|60
```

## Share to phone

SELECT > Share to phone connects the PSP to your Wi-Fi and shows a QR code. Scan it with your phone
(on the same Wi-Fi) and you get a page with your exports and songs: tap one to save it. If you type the
address instead, it asks for the 4-digit code on the PSP's screen (a new one every time). The PSP uses
the first Wi-Fi connection saved in its Network Settings (△ tries the next one). Closing the window
turns Wi-Fi off again.

## Serum wavetables

Put wavetable WAVs (like the ones in Serum's Tables folder) in `PSP/GAME/PSPFL/wavetables`. In the
Browser, under Wavetables (Serum), ✕ loads one into Syrum's oscillator A and △ into oscillator B.

## Songs, export and DS-FL

- Songs save to `PSP/GAME/PSPFL/projects` as `.dsfl` files, the same format DS-FL uses. Songs from
  your DSi open on the PSP. Songs with more than 8 tracks or 16 patterns open on DS-FL without the
  extra ones.
- Export the song or the current pattern as a WAV. Files go to `PSP/GAME/PSPFL/exports`.
- Import MIDI turns a `.mid` into a project with your drum kit and the General MIDI sounds.
- New song starts empty or from the starter beat, or from your own templates (Save as > template).
- Save as > Save + collect samples puts the song and every WAV it uses in one folder in `projects`,
  so you can move it to another PSP without losing sounds.
- Before New song or Open replaces a song with unsaved changes, PSP-FL asks to save. If you don't, it
  still keeps a copy as `projects/_lastsong.dsfl`. While you work it also autosaves to
  `projects/_autosave.dsfl` every 2 minutes (Settings can turn that off).
- If the battery drops to 5%, PSP-FL saves a `_backup` copy of your song.

## Drum kits

Three of my Y2KRAZY kits come with it: Vol 1, Vol 2 and Young Money. They're free to use in your
own beats. Just don't resell them or reupload them as a kit.

## If it won't start

- Make sure the folder is `PSP/GAME/PSPFL` with `EBOOT.PBP` inside, not an extra folder in between.
- Homebrew only runs with custom firmware. If other homebrew doesn't run either, that's the issue.
- If it crashes, there's a `boot_log.txt` in `PSP/GAME/PSPFL`. [Open an issue](../../issues) with your
  PSP model, your firmware and that file.
- Hold L + R while it starts to put the settings back to default.

## What's in this repo

| Folder | What's in it |
|---|---|
| `src/core`, `src/syrum` | The DS-FL engine: audio, mixer, instruments, files and the Syrum synth |
| `src/ui` | The PSP-FL interface |
| `src/plat` | The PSP backend, and a PC backend for testing |
| `data/PSPFL` | What goes on the Memory Stick next to the app: the default kit, the drum kits and the General MIDI bank |
| `tools/` | The PC simulator scripts, the UI checker, the art generators and the release packager |
| `tests/` | Unit tests, and fuzzers for the song, WAV and MIDI loaders (`bash tests/fuzz/run.sh`) |

## Building it yourself

PSP-FL builds with the [pspdev](https://github.com/pspdev/pspdev) toolchain.

```
make
```

That gives you `EBOOT.PBP`. With Docker:

```
docker run --rm -v "$PWD":/work -w /work pspdev/pspdev make
```

To package the release zip: `bash tools/package.sh v1.1.0`.

The PC simulator runs the real app against fake PSP hardware, plays a button script and saves a
picture of every screen, then checks them for text spilling out, things off screen and overlapping
borders:

```
make -f Makefile.host
bash tools/run_sim.sh tools/s_tour.txt shots
```

`DESIGN.md` has the layout rules the screens follow. Changes to the screens should pass the checker
in every theme (`bash tools/run_theme.sh <theme number>`).

## Made with AI, and open for you to improve

Yes, I used AI to build this. I came up with PSP-FL, decided what every feature does and tested the
builds on my own PSP. Claude wrote the code from my direction. Without it I wouldn't have been able
to make a DAW for a 2004 handheld.

That also means it's far from perfect, and I'd love for people to take it further. Fork it, fix
what bugs you, add the instrument you wish it had, port it to another console, make it yours. If you
build something cool on top of it, open a pull request or just send it to me. `CONTRIBUTING.md` has
the basics. Tell me what you want added in the issues and I'll keep building.

## License

PSP-FL is free software under GPL-3.0 (see `LICENSE`). Other people's code and assets used in it are
credited in `THIRD_PARTY_NOTICES.md`.

Made by y2krazy. Inspired by FL Studio, not affiliated with or endorsed by Image-Line.
