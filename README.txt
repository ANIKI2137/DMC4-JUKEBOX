DMC4 JUKEBOX v2.0 - original Devil May Cry 4 (Steam, DX9 exe: DevilMayCry4_DX9.exe)

Plays your own music tracks instead of the game's regular Nero and Dante battle themes, with an in-game panel.
Fan-made, free, non-commercial, not affiliated with Capcom. No game files or music are included or modified; it is a
dsound.dll proxy loaded next to the game. The panel background is Devil May Cry 4 promotional artwork (c) Capcom,
used here for a free fan project. Use at your own risk. Back up your saves if you like to be careful.
The panel font is Pirata One (SIL Open Font License, see DMC4_Jukebox\fonts\OFL-PirataOne.txt).

INSTALL
 1. Copy dsound.dll, DMC4_Jukebox.ini and the DMC4_Jukebox folder into the game folder (next to DevilMayCry4_DX9.exe).
 2. Put mp3 / flac / wav / wma / m4a files into DMC4_Jukebox\music.
 3. Start the game. F9 opens the panel.
 While the panel is open the game ignores the keyboard and mouse (gamepads are never blocked). The panel uses your normal Windows
 mouse pointer; if the game keeps hiding it, the panel draws a similar arrow instead. Where the game shows its own cursor
 (title screen, menus) the mouse is left alone. If that ever clashes
 with another plugin such as DMC4Hook, set BlockGameInput=0 in the ini. To uninstall, delete dsound.dll.
 Some antivirus programs distrust any unsigned dsound.dll; the full source is in the source folder.

USE
 F9   open / close the panel (mouse works too). Two tabs: Combat and Options.
 Combat: Dante is on the left (red), Nero on the right (blue). Pick a track for each, or "the game's own music".
 Options: track mode (repeat the selected track / next track each fight / shuffle) and the on-screen track name.
 Hotkeys: Up/Down choose, Enter use, Left/Right change (Dante / Nero on the Combat tab), Tab next tab, Esc back,
      M track mode, R rescan the music folder, F7 / F8 previous / next combat track, F9 close.
 BackgroundOpacity in the ini (0-100, default 35) sets the picture; 0 = plain panel.
 Files can be added while the game runs: open the panel and press R.
 Cutscenes, boss fights and everything else keep the game's own music; only the regular Nero / Dante battle themes
 are replaced.
 FLAC tracks are normalised by perceived loudness (LUFS) to roughly the game's level and follow the in-game music volume.
 Digital silence at the very start of a FLAC track is skipped, so the music is heard from the first beat (SkipLeadingSilence=0 in the ini turns this off).

IF SOMETHING IS WRONG
 Settings are in DMC4_Jukebox.ini (all optional). Log=1 writes DMC4_Jukebox.log next to the exe: attach it when
 you report a problem and say what you heard and where (mission, room).

TESTED
 Original Steam DX9 version only. Other versions (Special Edition, DX10) are not supported.

BUILDING
 See source\build.sh (clang + lld-link + llvm-dlltool; source\imports\*.def create the import libraries; no CRT or
 other libraries). Add -DNO_BG to leave the background picture out.

FEATURES
 - In-game panel with a side gradient and red-to-blue border: Dante on the left (red), Nero on the right (blue), a header
   hint showing the room and which character's track is playing, and a matching on-screen toast with the track name.
 - Tracks are preloaded in the background, so a fight's track starts within about 60 ms of the fight beginning;
   shuffle and "next track each fight" prepare the next track as soon as a fight ends.
 - Pause menu: your track is lowered and its bass is cut like the game's own music, then returns smoothly.
 - Music cuts instantly at doors and teleports, like the game's own battle theme.
 - Alt-tab safe: the track and the game's volume are restored when you return to the game.
 - Handles Bloody Palace floors, retries, quitting to the menu and the title screen benchmark.
