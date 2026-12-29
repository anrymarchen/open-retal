# Running the original for comparison

DOSBox Staging 0.83.1 is unpacked in `emulator/dosbox` (not installed). It runs a copy of the game in `emulator/game/RETAL`; the program insists on a folder called `\RETAL`. Sound is muted.

From `emulator/`:
- Start: `dosbox/dosbox-staging-v0.83.1/dosbox.exe --noprimaryconf --nolocalconf --conf original.conf --noconsole`
- Keys and screenshots, sent to that window only: `emu.ps1 keys "space wait:1500 hold:down:300"`, `emu.ps1 shot name.png` (saved in `capture/`)
- Read the plane's position: `node state.js 2`. Move the plane: `node place.js X Z ALTITUDE`
- To the quick mission: space four times, enter twice, 6, space. It starts at X 0, Z 0, altitude 3000 units, heading 180.

Our view of the same spot, for side-by-side comparison: `node tools/trial/shot.js out.png "2 0 -2533 2252 180 -20"`.

DOSBox's local memory interface (port 8086, this PC only) is on while the emulator runs.

## Sound
- `emulator/play.cmd` starts the original with sound, for playing. Don't run it during automatic comparisons: the scripts can't tell the two windows apart.
- MIDI must be off (`mididevice = none`, `mpu401 = none`). Otherwise the game's music goes to the Windows synth with the wrong instruments, and it ignores DOSBox's volume.
- With MIDI off the music is right (confirmed by the user, 2026-12-28). Use this version as the reference for step 6.
