# Your own files in place of the original ones

Put files in `override/`, then run `node tools/trial/build.js` again (a page opened by
double-click cannot read folders, so the build packs them into it). Your files stay yours:
git ignores everything in `override/` and `game/` except the readmes.

## Naming

`override/<kind>/retal<AA>-<NN>.<ext>`: the archive (`00` for RETAL.00, `01` for RETAL.01)
and the number of the resource in it, counted from 0. `build/trial/inventory.json` lists all
of them. Sounds are replaced by name instead (docs/sound.md).

## What works

| Kind | Status |
|---|---|
| `gfx` | PNG. Only the pictures in the table below so far. |
| `sound`, `music` | WAV, in the C version, when the launcher is set to replacement files. Names: docs/sound.md, "Replacing sounds". |
| `models`, `text` | Not supported yet. |

| File | Picture | Size |
|---|---|---|
| `gfx/retal00-08.png` | Cockpit panel | 320x88, or the whole 320x276 sheet; times 1 to 8, across and down separately |
| `gfx/retal00-01.png` | Title picture | 320x200 times 1 to 8 |
| `gfx/retal00-04.png`, `-05`, `-06`, `-07` | Mountain, command room, enrolment screen, the sky behind the menus | 320x200 times 1 to 8 |
| `gfx/retal01-04.png` to `-07` | The base picture of each theatre | 320x200 times 1 to 8 |

The menu draws its text, planes and weapons on top of these, in the original's pixels.

A starting point: `build/trial/cockpit-sheet.png` is the original sheet at 4 by 5.

- Only the panel (the top 88 rows of the sheet) is used. Gauges, lamps, messages and the
  three small screens are still drawn by the port, in the original's pixels, on top of your
  picture: keep the layout. The screens cover their rectangles completely.
- A file that is misnamed, not a PNG, the wrong size or over 8 MB is ignored and the original
  is shown; the build and the page say why.
