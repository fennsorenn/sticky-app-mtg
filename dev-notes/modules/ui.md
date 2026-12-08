# UI (`src/main.c`)

Status: built and installed to slot 1; not yet tested on the device.

## Tiles and seating

Each player's tile is drawn inside a rotated sticky_ui frame facing that player
(`sui_frame`, see `../sdk/dev-notes/modules/sticky_ui.md`). There is one seat table per
player count. With the 4-player 1-2-1 layout the two single players sit at the short
ends, so their tiles use rotation 90/270.

Because all drawing and hit testing go through the frame, tile code is written once
in the tile's own upright coordinates.

## Badges

A tile shows badges for non-zero counters, commander damage and held markers.
Commander damage badges are ordered left to right as that player sees the opponents.

- Tap a badge to select it; UP/DOWN or a swipe up/down (in the tile's orientation)
  changes the value.
- A selected marker is handed over by tapping another tile; UP/DOWN pass it around the
  table (`mtg_pass_marker`) and keep it selected.

## Player details page

Opened by a long press on a tile, rotated like the tile. Steppers for life, every
counter, commander damage per opponent (in seating order), and marker toggles.

## Menu

Drawn upright. Player count, starting life, 4-player seating (2-2 / 1-2-1, applies
immediately), new game.

## Open

- On-device test by the user still pending.
