# Effects

Every effect at a glance: what it looks like, and what to know before using it. One
effect a file, `weui_gfx_effect_<name>.c/h`, all of them reached through
`weui_gfx_effects.h`. The demo `WeUi_DrawDemo_Transitions` plays each transition with its
name on it.

## Common to all transitions

- `frames` is the length of the run, paced by whoever draws the incoming scene - or, in bands,
  by the runner at the main rate. Think of
  it in ms: `WeUi_Gfx_Effect_Frames(ms, fps)` turns a length into frames at the rate they
  will be drawn.
- `renderIncoming` draws one live frame of the arriving scene: it must clear the drawing
  frame itself and must not push it. The old picture is whatever is on the panel when the
  call is made.
- The run blocks until it is over and returns `RET_STATE_ERR_BUSY` if another effect is
  playing: they cannot nest.
- No transition takes a frame buffer of its own - the drawing frame and the aux frame are
  all there is, which is why some of them work in a set order.
- A pixel goes through the driver one call at a time, unless the driver shows its frames as
  memory (`WEUI_DISPLAY_FRAME_MEM`): then the composes work on them directly, and a big panel
  can afford them. Effects reach pixels only through `compose.h`, so that both ways stay one.
- A driver that shows its frames and takes bands (`WEUI_DISPLAY_BANDS` too) gets every
  transition but `Ripple` composed band by band straight into its band buffers: the incoming
  scene is drawn once and holds still for the run, the frames are paced at the main rate, and
  nothing is drawn again or copied about. Where pictures and bands are 5-6-5 alike, `Fade`,
  `Flash`, `Dim`, `Rotate` and `Pixelate` mix in 5-6-5, 32 steps of a weight.
  `WeUi_Gfx_Effect_SetBands(false)` plays the scene live, the old way.
- Sizes are shares of the panel, so a big one looks as an LED one does - but for the column
  width of `Rain` and `Melt`, the caller's: a few px are threads on a 466 px panel.

## Between scenes

A transition between scenes is a function of the app's that plays one effect, or a few in
a row, into the `renderIncoming` it is handed:

```c
#define DISSOLVE_MS 400

static void Dissolve(VoidFunc_t renderIncoming) {
    WeUi_Gfx_Effect_Dissolve(renderIncoming,
                             WeUi_Gfx_Effect_Frames(DISSOLVE_MS, WEUI_GFX_FPS_CTRL_DEF_RENDER_FREQ));
}
```

The scene manager plays it: `return WeUi_Gfx_SceneMgr_GoTo(target, Dissolve);` from an
`OnInput`, `cfg.Intro` on start-up, `WeUi_Gfx_SceneMgr_PlayIntoActive(Dissolve)` to hand
the panel back after a notice. It draws the incoming scene at the main render rate, which
is why the length converts at the default one - and why a rate lowered from the shell
slows every transition down for a closer look.

## Painters and solo effects

| Effect | Looks like | Worth knowing |
| --- | --- | --- |
| `Plasma_Paint` / `Plasma_Play` | Three sine waves beating into a shifting colour field | `Paint` is one frame for a scene to drive, `Play` the whole animation blooming out of the dark. Look per call through `WeUi_Gfx_Effect_PlasmaCfg_t` |
| `Perlin_Paint` / `Perlin_Play` | Noise clouds condensing out of the dark | Same split as plasma |
| `Perlin_PaintField` | The same clouds, every part moved on its own | Time, threshold, hue and offset are the caller's: the breathing, drifting field of `WeUi_DrawDemo_Effects` |
| `Static_Paint` | TV static: every pixel a random hue, or off | One frame, nothing to configure; drive it at the rate the grain should crawl |

## Transitions

### Fades - the whole picture changes at once

| Effect | Looks like | Worth knowing |
| --- | --- | --- |
| `Dim` | The old picture dims to black, the new one comes up out of it | The two never mix |
| `Fade` | The old picture melts into the new one | Mixed per pixel; unlike `Dim` it never goes dark |
| `Flash` | The old picture burns out to white, the new one comes up out of it | |

### Slides - pictures move

| Effect | Looks like | Worth knowing |
| --- | --- | --- |
| `Push` | Both pictures slide together; the new one overshoots and springs back | Shape per call through `WeUi_Gfx_Effect_PushCfg_t`. The bounce is in px, clamped, so a long and a short axis bounce alike; a swing under 2 px is skipped. While past the edge, the trailing lines are blank |
| `Swipe` | `Push` without the bounce: thrown in, braking onto the edge | |
| `Cover` | One picture slides over the other, which stands still | `WEUI_GFX_EFFECT_COVER_IN` brings the new one in over the old; `_OFF` slides the old one off the new |
| `Curtain` | The old picture parts down the middle, halves drawn off to the sides | `WEUI_GFX_EFFECT_AXIS_VERTICAL` parts it up and down instead |
| `Interlace` | The new picture slides in row by row, alternate rows from either side | |

### Reveals - the new picture shows through a moving edge

| Effect | Looks like | Worth knowing |
| --- | --- | --- |
| `Dissolve` | The new picture bleeds through pixel by pixel | Too few frames turn it over in visible clumps |
| `Blocks` | The new picture turns over block by block, in scattered order | A dissolve in 6x5 blocks; the order is the same every run |
| `Blinds` | The new picture opens slat by slat, each slat from its top | Five slats down the panel |
| `Reload` | The old picture is wiped off left to right to black, the new one drawn in the same way | Half the run dark-going, half coming |
| `Wave` | The new picture floods in left to right behind a wavering front | Two crests down the panel, wavering a fifteenth of its width |
| `Rain` | The new picture runs down column by column, each starting when it will | `columnPx` sets the column width: 1 is a drizzle, wider falls in sheets; size it to the panel |
| `Melt` | The old picture's columns sag and drop off, the new one above | `columnPx` as for `Rain`; a few px melt in chunks as Doom's screen did |
| `Ripple` | The new picture spreads out of the centre behind a wavering, lit crest | `WEUI_GFX_EFFECT_RIPPLE_DIAMOND` makes it a diamond reaching every corner at once. The costliest: `atan2` and a root per pixel |

### Warps - the picture is reshaped

| Effect | Looks like | Worth knowing |
| --- | --- | --- |
| `Zoom` | The new picture grows out of the centre, scaled whole | Nearest-pixel scaling: small, the picture reads as noise. Shrinks in place, two passes a frame |
| `Rotate` | A card turned on its vertical axis: the old side narrows to an edge, the new opens out | A flip, not a turn in the plane - on a wide panel a turned picture would leave its corners bare |
| `Pixelate` | The old picture breaks into coarse blocks, the new one sharpens out of them | Coarsest block is a share of the panel height |

### Particles - the picture flies

| Effect | Looks like | Worth knowing |
| --- | --- | --- |
| `Morph` | The old picture breaks into its ink, and every point flies to its place in the new one | The caller owns the pair array and sets its capacity; a rectangle or the whole panel, a colour left out as background |

## Writing one

A transition is a row compose handed to `WeUi_Gfx_Effect_RunRows`: it writes one row of the
frame, all of it, from the two pictures - the old one parked in the aux frame, the new one in the
drawing frame - into `WeUi_Gfx_Effect_Out`. Rows come top to bottom, from 0 every frame, so what
a frame shares between its rows (a column's turn, a grid) is worked out on row 0.
`weui_gfx_effect_compose.h` is its kit, private to `effects/`: `RowOld`/`RowNew` for a run of a
picture's pixels from anywhere, `RowOldPx`/`RowNewPx` for one, `RowFill`, `RowSet`, `RowFaded`,
`Rows565` for loops in 5-6-5, `Smooth` for the default ease, and `Blank`, `Lighten`, `Turn`,
`ColumnRun`. Pixels move raw, so the driver's brightness is not applied twice.

Without bands the runner puts the rows back over the drawing frame one by one, the incoming
scene drawn into it every frame - which needs a row that reads the new picture only on its own
row and below. One that does not (a zoom, a slide up or down) also hands `RunRows` a frame
compose that works on the drawing frame in place, as `RunTransition` takes it: it puts the old
picture back over the new one wherever the old one still shows, with `PutOld`, `MoveNew` and
`SetNew`. `make run BANDS=1 FRAME_MEM=1` holds the two to each other frame by frame.

A solo effect is a paint callback handed to `WeUi_Gfx_Effect_RunSolo`.

A new effect gets a file pair of its own, a line in `weui_gfx_effects.h`, a row here, a step in
the transitions demo and a line in the tests' `Test_TransitionsInBands`.

## Particle morph

`WeUi_Gfx_Effect_Morph(incoming, frames, area, scratch, capacity)` samples the outgoing and first incoming picture in scan order, excluding one background colour. Pass a rectangle to morph a widget or NULL for the whole display against black. Set `ParticleSize` to the side of each square in pixels (zero defaults to one). Squares are clipped to the area. Intermediate frames clear the rectangle to the selected colour and paint moving points. The surrounding scene stays live and the final frame uses the incoming scene at full resolution.

The caller supplies an array of `WeUi_Gfx_MorphPair_t`. Its length bounds the particle count and memory cost. Smaller shapes can contribute the same pixel to several pairs. Use `WeUi_Gfx_Morph_Draw(pairs, count, progress)` with hand-paired points for meaningful matches such as two eyes. Restore the layer background before each draw. Run `make -C tests T=morph` for the local timer and full-screen examples.

LED grids use `WeUi_Gfx_Dots_MorphStart(morph, dots, grid)` to capture the displayed lights and initial target. Call `WeUi_Gfx_Dots_MorphUpdate` each animation frame with the current source and destination grids and elapsed seconds. Each endpoint keeps the ordinary LED renderer’s fading trail. NULL retains that endpoint. The start pairs every displayed light with a target through rank matching, so the whole silhouette flies; `WeUi_Gfx_DotsMotion_t.Spread` sets how wide the paths swing. A target light lit after the start fades in without a flight. Render over the previously shown picture and include the final progress of 255 before returning to ordinary grid rendering.

`WeUi_Gfx_Dots_MorphFrameWith` accepts a path callback and caller-owned context. The callback receives the live endpoints, local eased phase, overall progress and the target cell’s place in the grid. Its return value is a panel-pixel offset from the linear interpolation. Direct, Arc, Wave and Orbit are supplied. `WeUi_Gfx_DotsMotion_t.Stagger` spreads the starts across the first share of the progress; zero starts every light at once. Without a motion configuration the renderer uses Arc and no stagger.

`WeUi_Gfx_Dots_PathRebirth` with `WeUi_Gfx_DotsMotion_t.Rebirth` makes the lights fall to the earth line along `Field` gravity, recolour there and rise into the target. The first 40% of the progress is the fall, the next 25% the recolour lying on the earth, and the rest the rise. The earth is the panel edge the gravity ray reaches; the app sets the gravity with `WeUi_Gfx_Dots_FieldSetGravity`.

`ShakeTempo` is the caller’s time scale for a shake: 1 keeps the library’s speed, 3 makes both the fall and the return three times slower. Set it with `WeUi_Gfx_Dots_FieldSetTempo` instead of editing the library.

A zero-initialized `WeUi_Gfx_DotsField_t` accepts shake impulses and touch segments in panel coordinates. Advance its clock against the grid it acts on (`WeUi_Gfx_Dots_FieldStep(field, dots, dt)`), render while active and render once more after it settles. A field can overlay any path or a single live grid: update the destination and use progress 255 to displace its current lights. The caller owns gesture recognition, time and both scene lifetimes.

A shake breaks up the live picture, gathers the lights around a travelling curved line and releases them to the live grid. `ShakeTempo` scales the fall and the return; the app sets it, so the duration is not fixed in the library. Each completed shake advances the seed used for the next flight.
