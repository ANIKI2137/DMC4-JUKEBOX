# DMC4 Jukebox

Plays your own music instead of the regular Nero and Dante battle themes in the original **Devil May Cry 4** (Steam, DX9 exe: `DevilMayCry4_DX9.exe`), with an in-game panel.

Cutscenes, boss fights and everything else keep the game's own music.

## Features

- In-game panel (F9): Dante on the left (red), Nero on the right (blue). The header shows the room and which character's track is playing, and a matching on-screen message shows the track name.
- Plays flac, mp3, wav, wma, m4a, aac and mid files.
- Tracks are preloaded in the background, so a fight's track starts within about 60 ms of the fight beginning. Shuffle and "next track each fight" prepare the next track as soon as a fight ends.
- FLAC tracks are normalised by perceived loudness (LUFS) to roughly the game's level and follow the in-game music volume.
- Digital silence at the very start of a FLAC track is skipped, so the music is heard from the first beat.
- Pause menu: your track is lowered and its bass is cut like the game's own music, then returns smoothly.
- Music cuts instantly at doors and teleports, like the game's own battle theme.
- Alt-tab safe: the track and the game's volume are restored when you return to the game.
- Handles Bloody Palace floors, retries, quitting to the menu and the title screen benchmark.

## Install

1. Download the zip from [Releases](https://github.com/ANIKI2137/DMC4-Jukebox/releases).
2. Copy `dsound.dll`, `DMC4_Jukebox.ini` and the `DMC4_Jukebox` folder into the game folder, next to `DevilMayCry4_DX9.exe`.
3. Put your tracks into `DMC4_Jukebox\music`.
4. Start the game and press F9 to open the panel.

To uninstall, delete `dsound.dll`.

Some antivirus programs distrust any unsigned `dsound.dll`. The full source is in this repository.

## Use

The panel has two tabs, and the mouse works too:

- **Combat:** pick a track for Dante and one for Nero, or "the game's own music".
- **Options:** track mode (repeat the selected track, next track each fight, or shuffle) and the on-screen track name.

| Key | Action |
| --- | --- |
| F9 | Open / close the panel |
| F7 / F8 | Previous / next combat track |
| Up / Down | Choose |
| Enter | Use |
| Left / Right | Change (Dante / Nero on the Combat tab) |
| Tab | Next tab |
| Esc | Back |
| M | Track mode |
| R | Rescan the music folder |

You can add files while the game runs: open the panel and press R.

While the panel is open, the game ignores the keyboard and mouse. Gamepads are never blocked. Where the game shows its own cursor (title screen, menus), the mouse is left alone.

## Settings

Settings are in `DMC4_Jukebox.ini`. All of them are optional, and each one is explained in the file. Some useful ones:

- `BlockGameInput=0` lets the game keep reacting while the panel is open. Use it if the panel clashes with another plugin such as DMC4Hook.
- `BackgroundOpacity` (0-100, default 35) sets the picture behind the panel. 0 gives a plain panel.
- `SkipLeadingSilence=0` stops skipping the silence at the start of FLAC tracks.

## If something is wrong

`Log=1` in the ini writes `DMC4_Jukebox.log` next to the exe. Attach it when you report a problem, and say what you heard and where (mission, room).

Only the original Steam DX9 version is tested. Other versions (Special Edition, DX10) are not supported.

## Building

You need clang, lld-link and llvm-dlltool. No CRT or other libraries are used.

```sh
cd source
sh build.sh
```

Add `-DNO_BG` to the clang line in `build.sh` to leave the background picture out.

## Credits and disclaimer

Fan-made, free, non-commercial and not affiliated with Capcom. No game files or music are included or modified: the plugin is a `dsound.dll` proxy loaded next to the game. The panel background is Devil May Cry 4 promotional artwork © Capcom, used here for a free fan project. Use at your own risk, and back up your saves if you like to be careful.

The panel font is Pirata One, under the [SIL Open Font License](DMC4_Jukebox/fonts/OFL-PirataOne.txt).
