/*
 * mtg_core.h - MTG life counter game state, independent of drawing and input.
 *
 * Plain C, no libc: builds both into the loadable app (freestanding) and into
 * host-side unit tests.
 *
 * Players are numbered clockwise around the table (the turn order), so "next
 * player" is always the one to the left.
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
#define MTG_NOBODY (-1)

/* Per-player counters. */
typedef enum mtg_counter {
  MTG_POISON,
  MTG_TAX,        /* commander tax, steps of 2 */
  MTG_SPEED,      /* 0..4 */
  MTG_ENERGY,
  MTG_EXPERIENCE,
  MTG_RAD,
  MTG_NUM_COUNTERS
} mtg_counter_t;

/* Markers only one player holds at a time. */
typedef enum mtg_marker { MTG_MONARCH, MTG_INITIATIVE, MTG_NUM_MARKERS } mtg_marker_t;

/* Seating for 4 players. */
typedef enum mtg_layout4 {
  MTG_LAYOUT4_2_2 = 0, /* two players on each long side */
  MTG_LAYOUT4_1_2_1 = 1 /* one at each end, one on each long side */
} mtg_layout4_t;

typedef struct mtg_player {
  int16_t life;
  uint8_t counters[MTG_NUM_COUNTERS];
  /* commander damage received from each opponent's commander */
  uint8_t commander[MTG_MAX_PLAYERS];
} mtg_player_t;

typedef struct mtg_game {
  uint8_t num_players;
  uint8_t selected; /* player the side buttons act on */
  uint8_t layout4;  /* mtg_layout4_t, used when num_players == 4 */
  int8_t marker[MTG_NUM_MARKERS]; /* holder or MTG_NOBODY */
  int16_t start_life;
  mtg_player_t players[MTG_MAX_PLAYERS];
} mtg_game_t;

/* Starts a new game. num_players is clamped to 2..5, start_life to 1..999.
 * The 4-player layout is kept. */
void mtg_new_game(mtg_game_t* g, int num_players, int start_life);

/* Selects the player the side buttons act on. Ignored if out of range. */
void mtg_select(mtg_game_t* g, int player);

/* Changes life by delta (clamped to +-MTG_LIFE_LIMIT). */
void mtg_add_life(mtg_game_t* g, int player, int delta);
/* Same, for the selected player (the side-button path). */
void mtg_add_life_selected(mtg_game_t* g, int delta);

/* Counters: delta is in steps (commander tax moves 2 per step). Clamped to
 * the counter's range. */
void mtg_add_counter(mtg_game_t* g, int player, mtg_counter_t c, int steps);
int mtg_counter(const mtg_game_t* g, int player, mtg_counter_t c);
/* Poison shortcut, kept for callers and tests: delta in counters. */
void mtg_add_poison(mtg_game_t* g, int player, int delta);

/* Commander damage from `source`'s commander to `target`. Positive damage is
 * also life loss (as in the rules); undoing (negative) gives the life back.
 * Clamped to 0..255. source == target is allowed: a player can be hit by
 * their own commander (e.g. after it was stolen). */
void mtg_add_commander(mtg_game_t* g, int target, int source, int delta);

/* Markers. Setting a holder takes it from whoever had it; MTG_NOBODY clears. */
void mtg_set_marker(mtg_game_t* g, mtg_marker_t m, int player);
int mtg_marker_holder(const mtg_game_t* g, mtg_marker_t m);
/* Passes a held marker to the next (dir > 0) or previous player around the
 * table, skipping players who are out. Returns the new holder. */
int mtg_pass_marker(mtg_game_t* g, mtg_marker_t m, int dir);

/* True if the player has lost: life <= 0, 10+ poison or 21+ commander damage
 * from a single commander. */
bool mtg_is_out(const mtg_game_t* g, int player);

/* Number of players not out. */
int mtg_players_left(const mtg_game_t* g);

/* Serialization for host key/value storage. Returns bytes written, 0 if buf is
 * too small. Load returns false (and leaves g untouched) on bad data. */
#define MTG_SAVE_SIZE (8 + MTG_NUM_MARKERS + MTG_MAX_PLAYERS * (2 + MTG_NUM_COUNTERS + MTG_MAX_PLAYERS))
int mtg_save(const mtg_game_t* g, uint8_t* buf, int len);
bool mtg_load(mtg_game_t* g, const uint8_t* buf, int len);

#endif /* MTG_CORE_H */
