# Changelog

## v1.3.0 (in progress)

**Jam online**
- Make a beat together over the internet, up to 4 people in different places. PSP and Vita can be in the same jam.
- Menu > Jam online: start a jam and send the 6-letter code, or type a friend's code to join.
- Everyone edits the same song at the same time: steps, notes, channels, mixer, playlist, automation,
  Gross Beef, Syrum, tempo. The light at the end of a channel shows where your friends are.
- Friends don't need your sounds: samples they don't have are sent over (up to 8 MB each) into
  `samples/Jam`. Your own kits, samples and songs are never touched.
- Play for everyone starts the beat on every PSP at the same moment. Pressing play yourself is just for you,
  and solo is too.
- If the connection drops you keep working; it reconnects by itself and your edits go in.
- Undo only takes back your own changes.
- Your song is kept as `projects/_beforejam` when you start or join a jam. Joining then opens your friend's.
- The host can lock the room, or remove someone (which locks it too). Friends who drop out still get back in.
- Only sounds from your PSPFL folder can ever be sent, and one jam can add at most 128 MB of friends' sounds.
- Needs a jam server (`server/`, one small program), with its address in Menu > Jam online.

## v1.2.0 (in progress)

**Slyce-X: chop by hand**
- In the channel settings, highlight Slyce-X and press △ to open the chop editor: a big waveform
  of the whole sample with a cursor.
- ←→ (or the stick) scrubs: the cursor moves and you hear the sample under it, like FL. ✕ plays
  from the cursor, △ cuts there, L + △ removes the cut, R + ←→ slides a cut left or right,
  ↑↓ jumps from slice to slice (and plays it), L + ↑↓ zooms in up to 64x for exact cuts.
- L = auto chop at the hits. R = timed: a cut every 1 bar, 1/2, 1/4, 1/8 or 1/16 at the song's
  tempo (press R again for the next). START = play till the end of the sample or just the slice.
  Up to 64 slices; they play and retrigger on C4 and up in the piano roll.
- Vita: tap the waveform to move the cursor and hear it, drag to scrub, double-tap to cut, drag a
  cut line to move it, tap the overview strip to jump.
- Auto chop is smarter on melodic samples: it listens over 10 ms instead of 6 ms, so a held bass
  note no longer counts as dozens of hits (a 4-chord sample went from 45 slices to the 12 real
  stabs). Drum loops chop the same as before.

**Longer samples**
- One sample can now use all the sample memory instead of 8 MB (about 1:35). That's several
  minutes on a PSP Slim / 3000 / Go and on Vita. The PSP measures its free memory at start-up.
- If a sample still doesn't fit, it loads at half the sample rate (twice as long fits) and says so.
  If even that is too long, it tells you how much would fit.

**Sounds**
- MP3 files load now: .mp3, and MP3 saved inside a .wav. Mono, stereo, 22-48 kHz, any bitrate. The
  silence encoders add at the start is trimmed, so MP3 drum hits land on the beat and loops have no
  gap. MP3s show up in the Browser and in "load folder as a kit". Decoder: minimp3 (public domain).

## v1.1.1

Safety fixes. Your songs, kits and settings stay as they are.

- Share to phone now has a 4-digit code, new every time you open it, so other people on the same Wi-Fi can't
  browse your songs. Scanning the QR code fills it in for you. Ten wrong codes pause the page for a minute.
- A phone that stops responding no longer holds a place on the share page.
- A damaged or tampered song can't make Gross Beef blast noise at full volume or break it until a restart.
- Songs can only load sounds from inside the PSPFL folder.

## v1.1.0

Everything here came from what people asked for after v1.0.

**Piano roll**
- Box-select notes with R + analog stick. Hold L too to select a time range across every key, like
  dragging FL's time ruler. Selected notes turn orange and are copied.
- R + d-pad moves the whole selection. The analog stick changes the length and velocity of every
  selected note.
- L + □ duplicates the selection right after itself (FL's Ctrl+B). With nothing selected it
  duplicates the whole pattern for that channel.
- R + □ pastes the copied notes at the cursor, in any pattern or channel.
- L + △ makes notes legato: each one stretches to where the next note starts (FL's Ctrl+L).
- R + △ cuts the note at the cursor in two.
- L + analog stick zooms in and out (8, 16, 32 or 64 steps on screen).
- ○ deletes the selection, ✕ on an empty spot clears it, L + R + □ selects everything.
- ✕ on a note copies its length, velocity and slide for the next note you place. Settings > Copy a
  note with: tap ✕ or hold ✕.

**Playlist**
- The same box select, move, duplicate (L + □), paste (R + □) and delete tools for clips.
- R + ✕ cuts a clip in two at the cursor.
- L + ←→ on a clip makes it a bar shorter or longer.
- L + analog stick zooms (10, 20 or 40 bars on screen).
- △ on a WAV in the Browser drops it into the playlist as an audio clip (and turns on SONG mode).

**Sampler**
- Slyce-X in the channel settings: auto (cuts at the hits) or 4, 8, 16 or 32 even slices. Slice 1
  plays on C4, slice 2 on C#4 and so on, so you can flip a loop in the piano roll. The slices show on
  the waveform.
- Reverse in the channel settings plays a WAV backwards (saved with the song).

**Channel rack**
- L + □ fills the channel's steps every 4 (press again for every 2, again for every 8). R + □ clears
  them.
- Three-button combos with L + R held: □ clones the pattern, △ duplicates the channel, ○ mutes it,
  ✕ solos it, ←→ shifts its steps, ↑↓ turns every step's velocity up or down. New help page:
  Rack combos.

**Mixer**
- 16 inserts instead of 8 (one for every channel). The mixer shows 8 at a time and scrolls with
  ←→. DS-FL opens these songs too; channels on inserts 9-16 play through insert 8 there.

**Gross Beef** (was Gross Beat)
- New TIME slots for half speed: 1/2 Spd 2 Bt and 1/2 Spd 1 Bt (half speed that restarts every 2
  beats or every beat), 3/4 Speed and 1/4 Speed. 1/2 Speed (a whole bar) is still there.
- New VOLUME slots: Sidechain 1/2, Half Bar Gate, Fade In 2 Bt, Fade Out 2 Bt.

**Syrum and Quadrosphere get new looks**
- Syrum fills the screen as a dark rack synth with four tabs: OSC (OSC A and OSC B with a 3D
  wavetable view showing all 8 frames, plus FILTER with a live curve), MOD (ENV 1, ENV 2, LFO 1 and
  LFO 2 with graphs and moving dots), FX (distortion, delay and reverb rack) and VOICE (voicing
  plus a keyboard that lights up as notes play). The preset name, master knob and output meter sit
  in the header.
- Quadrosphere fills the screen in a blue "power synth" look: a MAIN page with the patch screen,
  orb and all four layers, MASTER TONE faders for brightness and noise, and A / B / C / D layer
  pages with a big wave screen and a mini layer mixer. Gold marks show which layers are on.
- Both work with touch on Vita: tap a tab or button, drag a knob up or down.

**Gross Beef on any insert**
- Gross Beef works on mixer inserts now, not just the master: pick an insert and press L + △.
  Up to 4 inserts at once (each uses about half a MB, so it stays light on PSP). An orange light
  next to the green one on the strip shows it's on. The master keeps its playlist lane.

**More presets**
- Syrum: 87 presets (45 new), sorted by type like a big wavetable synth's factory bank: leads,
  bells, keys, plucks, chords, synths, pads, vox, brass, bass (including three 808s), arps, seqs
  and FX.
- Quadrosphere: 55 presets (31 new), sorted into 13 categories: Pads + Strings, Synth Long,
  Synth Poly, Synth Short, Synth Bass, Keyboards, Bells + Vibes, Organs, Human Voices, Textures,
  String Machines, Retro Land and Hits + Bits. Old songs keep their Quadrosphere sounds.
- Presets are built from code, so they add almost nothing to memory.

**Quadrosphere layout**
- Three columns like a power synth: controls on the left, the patch screen in the middle (NOTES
  or LAYERS view), controls on the right. MAIN has mode, motion, lofi, level, mute and solo; each
  layer page has source, octave, semi, frame, level, detune and decay plus a layer mix view.

**Updating is safe**
- Tested: 62 songs saved by v1.0 open in v1.1 and save back with nothing lost. Updating never
  touches your songs, samples, exports, settings or your own kits. There's a small update zip
  with just EBOOT.PBP.

**New names**
- Gross Beat is now Gross Beef, the slicer is Slyce-X and the Synth is Citrus (Syrum and
  Quadrosphere keep their names). Songs open the same as before.

**Songs**
- New song asks: empty (no beat), the starter beat, or one of your templates.
- Save as > Save as a template.
- Save as > Save + collect samples: one folder with the song and every WAV it uses, to move a song
  to another PSP without losing samples (like Ableton's Collect All and Save). Songs in folders show
  up in Open song.
- Unsaved changes: New song, Open and Import MIDI ask to save first. Not saving still keeps a copy in
  `projects/_lastsong.dsfl`.
- Autosave every 2 minutes to `projects/_autosave.dsfl` (Settings > Autosave).

**Sounds**
- FL Studio's own WAVs load now. Its stock and legacy samples are Ogg Vorbis inside a WAV, which
  used to show "unsupported WAV".
- Also new: OGG files, Microsoft ADPCM, A-law, u-law, 64-bit float, WAVs with more than two
  channels, 24-bit in 32-bit containers, and WAVs whose data comes before the format chunk.
- MP3 saved as .wav now says so instead of "unsupported".

**Quadrosphere** (new instrument)
- Four stacked layers, each with its own source (sine, saw, square, pulse, choir, organ, glass,
  strings, air, bell, tine or one of Syrum's wavetables), octave, semitone, detune, level and decay.
- Pad, Keys, Bell and Pluck modes, plus Motion, Lofi (wobble, saturation, bit crush), Noise and Bright.
- 24 presets across pads, keys + bells and lofi. Browser > Quadrosphere, then EDIT in the channel
  settings. It renders its sound once, so it plays with no extra CPU.

**Serum wavetables**
- Put wavetable WAVs in `PSPFL/wavetables`. Browser > Wavetables (Serum): ✕ loads into Syrum osc A,
  △ into osc B. Reads Serum's frame size from the file, picks 8 frames across the table.

**Share to phone**
- SELECT > Share to phone: connects to Wi-Fi and shows a QR code. Scan it on your phone to get a page
  with your exports and songs; tap one to download it.

**PS Vita (native, beta)**
- A Vita build (PSP-FL.vpk) with a sharp 960x544 picture, touch screen (tap, drag, double-tap to
  delete, drag knobs) and the rear touch pad as L and R.
- Touch also works in the menu, file lists, keyboard, help, channel settings and Quadrosphere.
- Reads the PSP version's folder inside Adrenaline (ux0:pspemu/PSP/GAME/PSPFL): its kits, samples,
  songs, MIDI and templates show up in the Vita app with no copying. Saving writes to ux0:data/PSPFL,
  so the PSP version's files are never changed.
- Settings > Touch: front + back, front only (default), back only or off. The back pad works as L / R,
  so holding the Vita there could get in the way of the d-pad.

**Docs**
- Nintendo Switch install (PPSSPP on Atmosphere), discovered by [@rximooo](https://www.instagram.com/rximooo/) on Instagram.
- Vita FTP tip for when USB shows the wrong drive.

## v1.0.0

The first public release.

- Channel rack, piano roll, playlist (16 tracks, 256 bars), mixer with 8 inserts and a master.
- Sampler, slicer, synth, Wave Draw, the General MIDI bank and the Syrum wavetable synth.
- Gross Beat on the master, with per-bar slots in the playlist.
- Automation clips, ghost notes, chord stamp, 808 slides, hi-hat rolls.
- Piano roll snap can be turned off (L + ✕) to move notes off the grid.
- USB mode to add sounds from a PC without quitting.
- Export to WAV, MIDI import, `.dsfl` songs shared with DS-FL.
- Themes: Classic, Dark, Candy, Game Boy and your own colours.
- Three Y2KRAZY drum kits.
