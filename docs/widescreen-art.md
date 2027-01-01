# 16:9: what has to be drawn (proposal, 2027-01-01; nothing built)

Today full screen shows the original's 4:3 picture with black bars. At 16:9 the landscape simply gets wider; only painted pictures have
a gap, left and right of the original.

## Sizes

| Screen | Original in the middle | Gap on each side |
|---|---|---|
| 4K, 3840x2160 (draw for this) | 2880x2160 | **480 px wide** |
| Full HD, 1920x1080 | 1440x1080 | 240 px |
| The original's own pixels | 320x200 | 54 (53.3 are seen) |

One original pixel is 9 x 10.8 px at 4K. PNG; transparent where the landscape shows through. Draw 20 px more towards the middle, so that
the seam can be fitted.

## Cockpit: 4 views, 8 pieces

y is counted from the top of a 2160 px high picture. The pieces stand on the lower edge.

| View | Left and right piece, each | Drawn from y | What goes on there |
|---|---|---|---|
| F1 front | 480 x 950 | 1210 | The panel goes on: side consoles, switches, the canopy rail. No working instruments: nothing there moves |
| F2 rear | 480 x 994 | 1166 | The white fuselage and wing roots behind the seat, the cockpit's rim |
| F3 left | 480 x 518 | 1642 | The sill goes on both ways: rail, grab handle, white skin outside |
| F4 right | 480 x 518 | 1642 | The same mirrored; could be F3's pieces turned round |

F5 and the outside views need nothing. The HUD, the three displays, the lamps and their places stay as they are.

## Menus: two pieces of 480 x 2160 a picture, drawn by the owner (2027-01-01)

Screens inside the TV frame need no art: see "The TV frame" below. That leaves 12 pictures, or 13 if enrolment has to be drawn.

| Picture | What goes on at the sides |
|---|---|
| Title | Clouds and the jet's glow |
| Credits (also shown without the lettering) | The same scene |
| Mountain | Rock on the left, the bunker on the right |
| Command room | The dark room, desk and window |
| Enrolment | To be tried with the TV frame's trick first: its frame is part of the painted picture |
| Sky behind the menus (main menu, theatre, plane, arming, best pilots) | Clouds |
| Mission control's monitor (missions, bases, war, log, outcome, promotion, Zulu Alert, quit) | Nothing to draw: the TV frame |
| Base pictures: Arizona, Pacific, Middle East, Europe | The landscape goes on |
| Endings in Europe: victory, draw, defeat | The scene goes on |

### The TV frame (owner, 2027-01-01; to be built with 16:9)

The frame is made wider by the program. Its left and right side move out to the edges of the screen; a small piece of the top and of the
bottom bar is repeated until the gap is filled. The original keeps the frame as four pieces of its own (`frame` in menu.c), so the sides
only have to be moved. The bars are a little uneven, thinner in the middle than near the corners, and dotted: the piece to repeat is taken
where the bar is even, or a step would show. Text, maps and buttons stay in the middle. Without 16:9 nothing changes.

The publisher's logo stands on black and needs nothing. Text and buttons stay in the middle.

## Style

- **A, fitting the original (proposed):** painted large, then reduced to the original's pixels (54 x 200 a side) and to that picture's own 16
  colours. It joins the original middle without a visible step.
- **B, everything new in high resolution:** the middle too, 3840x2160 a picture. Smooth sides beside a coarse middle would look wrong, so B
  only works as a whole set. Instruments would have to be redrawn as well.

Order: F1 first, as the test of the style; then F2 to F4, the sky and the monitor; then the rest. Without art the sides stay black in
menus, and the front view can show the landscape down to a plain dark console.

Open: pictures made by extending the original art may count as derived from it. Until that is settled they stay out of the public
repository (ROADMAP, "Still open") and load from `override/`.
