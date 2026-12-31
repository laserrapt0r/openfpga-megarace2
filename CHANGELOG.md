# Changelog

## 1.0.2 – 2026-12-31

- The time limit for the SD card no longer runs while the Pocket menu is open. Without this the game could crash if the menu was opened during loading, stayed
  open for more than about 45 seconds and the card did not answer meanwhile. Found in the simulator, not seen on the device

## 1.0.1 – 2026-12-31

- The core no longer has a time limit for waiting on the graphics unit, which stands still while the Pocket menu is open. A precaution: no crash after a
  long pause is known in this core

## 1.0.0 – 2026-12-29

- First full release. For everyone who still has 0.3.2, it also brings the changes of 0.3.3 to 0.3.5 below
- Naming saved games: A now adds a letter and B deletes one while the pointer is on the name, instead of Y and X
- Saved games can be renamed without loading them: change the name and confirm with Select or the Enter key
- The core is now called *MegaRace 2* everywhere. When updating, delete the three old entries `MegaRace II (...).json` in
  `Assets/megarace2/laserrapt0r.MegaRace2/`, otherwise every language is listed twice

## 0.3.5 – 2026-12-28

- USB keyboard and mouse in the dock: play and use the menus as on a PC, type the names of saved games, adjustable mouse speed
- Analogizer support: video output on analog screens and PlayStation controllers via SNAC, see *Core Settings*

## 0.3.4 – 2026-12-28

- New cheats in *Core Settings*, all off by default and without a restart: higher top speed, no damage, endless ammo, money,
  start track, number of laps, track map, and quitting a race with the current position
- With the higher top speed, the busiest race scenes can run slightly slower

## 0.3.3 – 2026-12-28

- Fixed bright flashes between videos and at the start of a race
- Smoother races: the whole game code is now translated before the race. Until now some of it was translated in the
  middle of busy scenes, which caused short stutters
- Saved games: if the save file cannot be read at first, it is no longer overwritten
- Buttons still held when a race ends no longer trigger something in the menu that follows
- Fixed several rare errors in the translation of the game code

## 0.3.2 – 2026-12-28

- The high picture size is now the default, as in the original game. Settings that are already saved stay as they are
- Saved games and replays can be named without a keyboard: in the name field, L and R change the letter, Y adds one and
  X deletes. To rename a saved game, load it, change the name and save it to the same slot

## 0.3.0 – 2026-12-28

- Races and videos are output with 400 lines instead of 480, so every line of the game has the same height and the picture
  keeps its size with the Pocket's CRT display modes. Menus stay at 480 lines
- New core setting *Races and videos*: 400 lines (default) or 480 lines as before
- Smoother menus: the garage now reaches the 40 frames per second the game allows, and the pointer moves more smoothly
- Fewer late frames in busy race scenes: the core now has its own FPGA build with a larger branch predictor

## 0.2.20 – 2026-12-27

- Fixed a permanently black screen when loading a race: a read command that gets lost on the way to the SD card is now
  noticed and repeated
- Error messages are always visible, even after the game has faded to black
- Smoother races when driving slowly or turning round: the still pictures the game shows there are unpacked ahead of time
- Fixed a freeze in the game itself that occurred when two cars crashed at almost exactly the same spot
- Faster picture copying in the races and in the load/save screen

## 0.2.19 – 2026-12-27

- Core description and button names shortened to the lengths the Pocket allows

## 0.2.18 – 2026-12-27

- When the game asks a question, such as whether to overwrite a saved game, A now answers "Yes" and B "No". "Yes" used to be on Y

## 0.2.17 – 2026-12-27

First public version.

- Runs the unchanged English, French or German GOG.com version of *MegaRace 2* from your own files
- Intro, videos, menus, races on all six tracks, music and sound effects, both picture sizes
- Settings and saved games are kept on the SD card, separately for each language. Every save carries a checksum and is read
  back after writing
- Track film is read from the card and unpacked ahead of time, so that busy scenes keep their speed
- The processor sleeps while the game waits
- `M.EXE` is recognised by its size and checksum
