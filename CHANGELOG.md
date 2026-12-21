# Changelog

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
- Slicer in the channel settings: auto (cuts at the hits) or 4, 8, 16 or 32 even slices. Slice 1
  plays on C4, slice 2 on C#4 and so on, so you can flip a loop in the piano roll. The slices show on
  the waveform.
- Reverse in the channel settings plays a WAV backwards (saved with the song).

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
