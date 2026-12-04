/*
 * mtg_core.h - MTG life counter game state, independent of drawing and input.
 *
 * Plain C, no libc: builds both into the loadable app (freestanding) and into
 * host-side unit tests.
 */
#ifndef MTG_CORE_H
#define MTG_CORE_H

#include <stdbool.h>
#include <stdint.h>

#define MTG_MIN_PLAYERS 2
#define MTG_MAX_PLAYERS 5
#define MTG_POISON_LETHAL 10
#define MTG_COMMANDER_LETHAL 21
#define MTG_LIFE_LIMIT 9999 /* display range guard, both signs */

typedef struct mtg_player {
  int16_t life;
  uint8_t poison;
  /* commander damage received from each opponent's commander */
  uint8_t commander[MTG_MAX_PLAYERS];
} mtg_player_t;

typedef struct mtg_game {
  uint8_t num_players;
  uint8_t selected; /* player the side buttons act on */
  int16_t start_life;
  mtg_player_t players[MTG_MAX_PLAYERS];
} mtg_game_t;

/* Starts a new game. num_players is clamped to 2..5, start_life to 1..999. */
void mtg_new_game(mtg_game_t* g, int num_players, int start_life);

/* Selects the player the side buttons act on. Ignored if out of range. */
void mtg_select(mtg_game_t* g, int player);

/* Changes life by delta (clamped to +-MTG_LIFE_LIMIT). */
void mtg_add_life(mtg_game_t* g, int player, int delta);
/* Same, for the selected player (the side-button path). */
void mtg_add_life_selected(mtg_game_t* g, int delta);

/* Changes poison counters by delta (clamped to 0..255). */
void mtg_add_poison(mtg_game_t* g, int player, int delta);

/* Commander damage from `source`'s commander to `target`. Positive damage is
 * also life loss (as in the rules); undoing (negative) gives the life back.
 * Clamped to 0..255; a player cannot damage themselves. */
void mtg_add_commander(mtg_game_t* g, int target, int source, int delta);

/* True if the player has lost: life <= 0, 10+ poison or 21+ commander damage
 * from a single commander. */
bool mtg_is_out(const mtg_game_t* g, int player);

/* Number of players not out. */
int mtg_players_left(const mtg_game_t* g);

/* Serialization for host key/value storage. Returns bytes written, 0 if buf is
 * too small. Load returns false (and leaves g untouched) on bad data. */
#define MTG_SAVE_SIZE (4 + 2 + MTG_MAX_PLAYERS * (2 + 1 + MTG_MAX_PLAYERS))
int mtg_save(const mtg_game_t* g, uint8_t* buf, int len);
bool mtg_load(mtg_game_t* g, const uint8_t* buf, int len);

#endif /* MTG_CORE_H */
