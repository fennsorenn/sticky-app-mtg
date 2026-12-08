# sticky-app-mtg

Life counter for Magic: The Gathering games on the seed OS for the Seeed
reTerminal Sticky: 2 to 5 players around the device, each with a seat facing
them. Life by tap, swipe or the side buttons, plus poison, commander damage
and the other common counters, player names and a match history. `manual/`
holds the user manual (German and English).

Build with [sticky-sdk](https://github.com/fennsorenn/sticky-sdk) next to this
directory: `make` (German) or `make APP_LANG=en`, `make install SLOT=n`,
`make test` for the unit tests. Releases (tags `v*`) carry both language builds
and a `manifest.json` for the device's app installer (Settings > Apps > Get apps).
