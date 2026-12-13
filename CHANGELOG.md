# Changelog

## 2026-12-14

- Fills dither their RGB565 output with an ordered 8×8 Bayer offset, and a soft spot mixes in 16-bit fixed point straight into the target, so 8-bit targets are unchanged and a slow ramp keeps its edges
- `WeUi_Gfx_Path_RoundRect` and `WeUi_Gfx_Path_Arc` build the two shapes every panel plate and ring used to hand-roll, with tests for their points and their error cases
- A turned glyph is resampled bilinearly instead of picking the nearest mask pixel, and the fingerprint follows its position, angle and sine, so rotated text keeps smooth edges and redraws when it moves

## 2026-12-07

- `WEUI_USE_COMPONENT__MORPH` turns the LED lights' flight and field and the particle transition off together; it requires `WEUI_USE_COMPONENT__DOTS`, since a morph has no separate picture to fly
- A cell's trail is held as 16-bit heat, so a slow decay no longer truncates to one step a frame and cuts a long trail to a few seconds; `WeUi_Gfx_Dots_TrailDecay` turns a lifetime in seconds into the pass's decay
- LED lights pair by rank matching only: the old reach cap is gone, and `Motion.Spread` sets how wide the flight swings
- A dots morph now keeps the target's fading trail, and its final frame stamps every target cell at its centre with the dot state ready for the ordinary frame pass
- `WeUi_Gfx_Dots_FieldStep` takes the grid's geometry, advances in 20 ms sub-steps and applies touch and rim forces there, so a large `dt` settles and `MorphFrameWith` only reads the field

## 2026-12-06

- Cloud matching and live morph updates keep their cell lists in the morph object instead of 16–32 KB stack frames, so a dots morph no longer overflows a small caller stack

## 2026-12-05

- LED morphs pair each light with the nearest free target cell, with a reach past which a light fades in place, and the start wave’s share is the caller’s; live endpoints, pluggable flight paths and transient shake and touch displacement came with the same change

## 2026-12-04

- Prototype particle morphs for regions and full scenes with caller-owned point pairs and host examples

## 0.1.0 - 2026-11-17

First public snapshot, with a fresh history.

- Drawing primitives, u8g2 text, images, animations, dithering.
- RGB and grayscale colour, optional alpha channel.
- Effects: 19 scene transitions, plasma/perlin/static painters, solo animations.
- Scene manager with a message ring, FPS pacing, timeouts, overlay and transitions.
- QR code and wrapped text block widgets.
- LED-strip indication subsystem (`ind/`).
- Host test suite with ASan/UBSan and golden frame hashes.
- Browser lab: the library as wasm with a timeline and a pixel loupe.
- MIT license; third-party notices for u8g2, fonts and optional dependencies.
