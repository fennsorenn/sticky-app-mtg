# Game core (`src/mtg_core.h`, `src/mtg_core.c`)

Game state and rules, independent of drawing and input. Tested on the host
(`test/test_mtg_core.c`, `make test`).

## Players

Numbered clockwise starting from the bottom-left seat; this is turn order and the
order used when passing markers.

## Counters

Per player, read with `mtg_counter`, changed with `mtg_add_counter`:

- poison
- commander tax (changes in steps of 2)
- speed (clamped 0-4)
- energy, experience, rad

Adding a counter type: add it to `enum mtg_counter` (before `MTG_NUM_COUNTERS`) and
give it its limits/step in the core, a label in `src/strings.h` and a stepper on the
details page ([ui.md](ui.md)). Counters are stored per player as
`counters[MTG_NUM_COUNTERS]` and `MTG_SAVE_SIZE` depends on it, so the save format
changes too.

## Markers

Monarch and initiative are exclusive (held by at most one player).
`mtg_set_marker` assigns one; `mtg_pass_marker` passes it around the table, skipping
players who are out.

## Layout

`layout4` selects the 4-player seating: 2-2 or 1-2-1.

## Save format

Version 2 (counters, markers and layout4 added).
