# Architecture (app-mtg)

MTG life counter, built against `../sdk` (`SDK_UI := 1`) into a loadable ELF for the
seed OS. Language via `APP_LANG=de|en`.

The device lies in the middle of the table; every player's tile faces that player.

## Modules

| Module | Status | Notes |
|--------|--------|-------|
| Game core (`src/mtg_core.*`) | implemented | Pure C, no sdk dependency; host tests via `make test`. Life, counters, commander damage, monarch/initiative markers, 4-player layout, save format v2. See [modules/mtg_core.md](modules/mtg_core.md). |
| UI (`src/main.c`, `src/strings.h`) | implemented, not yet tested on device | Branch `feature/app-ui`. Rotated player tiles (sticky_ui frames), badges, details page, menu. Built and installed to slot 1. See [modules/ui.md](modules/ui.md). |
| Home icon (`src/icon.h`) | implemented | Branch `feature/app-icons`. Generated from Lucide `layers` (license embedded) with `../sdk/tools/svg2icon.py`; regenerate to change it. App sets `.icon = kIcon` (sdk API v2; a v1 host rejects the app). |

## Key decisions

- Players are numbered clockwise from the bottom-left seat, which is also turn order.
- Rotation is done with sticky_ui frames, which rely on the sdk's `STICKY_TEXT_ROT*`
  flags; the OS implements them in `../os` branch `feature/app-text-rotation`.
