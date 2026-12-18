DMC4 JUKEBOX v1.11.6 - original Devil May Cry 4 (Steam, DX9 exe: DevilMayCry4_DX9.exe)

Plays your own music tracks instead of the game's combat and (optionally) boss music, with an in-game panel.
Fan-made, free, non-commercial, not affiliated with Capcom. No game files or music are included or modified; it is a
dsound.dll proxy loaded next to the game. The panel background is Devil May Cry 4 promotional artwork (c) Capcom,
used here for a free fan project. Use at your own risk. Back up your saves if you like to be careful.

INSTALL
 1. Copy dsound.dll, DMC4_Jukebox.ini and the DMC4_Jukebox folder into the game folder (next to DevilMayCry4_DX9.exe).
 2. Put mp3 / flac / wav / wma / m4a files into DMC4_Jukebox\music.
 3. Start the game. F9 opens the panel.
 It coexists with DMC4Hook (that one uses dinput8.dll). To uninstall, delete dsound.dll.
 Some antivirus programs distrust any unsigned dsound.dll; the full source is in the source folder.

USE
 F9   open / close the panel (mouse works too). Tabs: Combat (Nero / Dante regular fights), Bosses (a track per boss
      or "the game's own music"), Options (volume, track mode, mute the game's music, boss replacement,
      unique fights, track name on screen). BackgroundOpacity in the ini (0-100, default 35) sets the picture; 0 = plain panel.
 Hotkeys: Up/Down choose, Enter use, Left/Right change, P preview, Tab next tab, Esc back,
      M track mode, D mute game music, B boss replacement, U unique fights, R rescan the music folder,
      F7 / F8 previous / next combat track, Shift+F7 / F8 previous / next boss track.
 Files can be added while the game runs: open the panel and press R.
 Cutscenes are never touched, and everything after Sanctus Diabolica keeps the game's own music.
 FLAC tracks are normalised by perceived loudness (LUFS) to roughly the game's level and follow the in-game music volume.

IF SOMETHING IS WRONG
 Settings are in DMC4_Jukebox.ini (all optional). Log=1 writes DMC4_Jukebox.log next to the exe: attach it when
 you report a problem and say what you heard and where (mission, room).

TESTED
 Missions 1 to 20 incl. the mission 19 boss rush, secret missions, Gallery, retry/continue menus and the title screen's
 benchmark on the original Steam DX9 version. Other versions (Special Edition, DX10) are not supported.

BUILDING
 See source\build.sh (clang + lld-link + llvm-dlltool; source\imports\*.def create the import libraries; no CRT or
 other libraries). Add -DNO_BG to leave the background picture out.

CHANGES IN 1.11.6
 - Fixed a one-time, split-second blip of custom music that could still slip through right when entering the title
   screen's benchmark (the 1.11.5 benchmark fix itself was correct, but the player-class check that detects the
   benchmark showcase could still read it before the game had finished setting it up, so a replacement track could
   briefly start before the plugin recognised the showcase and stepped back). The plugin now keeps re-checking for a
   short moment right after combat starts, and holds off starting a track during that moment, instead of trusting a
   single check on the very first tick.

CHANGES IN 1.11.5
 - Fixed music misbehaving in the title screen's benchmark: the jukebox used to react to each of the benchmark's internal
   scene changes as if they were real room transitions (blip of stock music, then a custom track, then a silence, then
   another custom track). The plugin now recognises the benchmark showcase directly (the player object's class name
   carries an extra suffix there that never appears during real gameplay) and leaves the game's own music alone for
   its entire run, including the end-of-benchmark score screen.

CHANGES IN 1.11.4
 - The plugin now asks the game which character you are really playing (Nero or Dante) instead of guessing it from the last
   battle theme. Fixes fights with their own music (e.g. the bridge fight), where the tab of the other character was used.

CHANGES IN 1.11.3
 - Volume matching of FLAC tracks now uses perceived loudness (ITU-R BS.1770 / EBU R128 LUFS, target -16, ini: NormalizeTargetLUFS)
   instead of plain RMS, so bright or very dynamic tracks no longer sound louder than others. NormalizeTargetLUFS=0 brings back the old method.

CHANGES IN 1.11.2
 - Boss Dante fights (mission 1, mission 10): a regular combat track can no longer start for a moment before Dante is recognised
   as a boss. The plugin waits (at most ~0.4 s) for the game's combat theme and the first enemy scan in those rooms, and prepares
   Dante's boss track in advance.

CHANGES IN 1.11.1
 - Shuffle ("track mode") now really picks from all tracks, not only the ones already loaded; it never repeats the
   track that just played, and the next track is prepared right after a fight ends.
 - A FLAC is decoded once and reused for every following fight (before, it was decoded again right after each fight
   started, which used a lot of memory and CPU for large files). Loudness analysis also happens in the background.
 - No new decoding starts while a fight's music is playing.
