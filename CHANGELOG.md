# Changelog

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

- Runs the unchanged English, French or German GOG.com version of *MegaRace II* from your own files
- Intro, videos, menus, races on all six tracks, music and sound effects, both picture sizes
- Settings and saved games are kept on the SD card, separately for each language. Every save carries a checksum and is read
  back after writing
- Track film is read from the card and unpacked ahead of time, so that busy scenes keep their speed
- The processor sleeps while the game waits
- `M.EXE` is recognised by its size and checksum
