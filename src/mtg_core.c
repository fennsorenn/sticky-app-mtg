#include "mtg_core.h"

#define SAVE_MAGIC 0x4D /* 'M' */
#define SAVE_VERSION 1

static int clamp(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static bool valid_player(const mtg_game_t* g, int p) { return p >= 0 && p < g->num_players; }

void mtg_new_game(mtg_game_t* g, int num_players, int start_life) {
  g->num_players = (uint8_t)clamp(num_players, MTG_MIN_PLAYERS, MTG_MAX_PLAYERS);
  g->start_life = (int16_t)clamp(start_life, 1, 999);
  g->selected = 0;
  for (int i = 0; i < MTG_MAX_PLAYERS; i++) {
    mtg_player_t* pl = &g->players[i];
    pl->life = g->start_life;
    pl->poison = 0;
    for (int j = 0; j < MTG_MAX_PLAYERS; j++) pl->commander[j] = 0;
  }
}

void mtg_select(mtg_game_t* g, int player) {
  if (valid_player(g, player)) g->selected = (uint8_t)player;
}

void mtg_add_life(mtg_game_t* g, int player, int delta) {
  if (!valid_player(g, player)) return;
  mtg_player_t* pl = &g->players[player];
  pl->life = (int16_t)clamp(pl->life + delta, -MTG_LIFE_LIMIT, MTG_LIFE_LIMIT);
}

void mtg_add_life_selected(mtg_game_t* g, int delta) { mtg_add_life(g, g->selected, delta); }

void mtg_add_poison(mtg_game_t* g, int player, int delta) {
  if (!valid_player(g, player)) return;
  mtg_player_t* pl = &g->players[player];
  pl->poison = (uint8_t)clamp(pl->poison + delta, 0, 255);
}

void mtg_add_commander(mtg_game_t* g, int target, int source, int delta) {
  if (!valid_player(g, target) || !valid_player(g, source) || target == source) return;
  mtg_player_t* pl = &g->players[target];
  const int before = pl->commander[source];
  const int after = clamp(before + delta, 0, 255);
  pl->commander[source] = (uint8_t)after;
  /* Only the amount actually applied moves life, so clamping at 0 cannot
   * hand out extra life. */
  mtg_add_life(g, target, -(after - before));
}

bool mtg_is_out(const mtg_game_t* g, int player) {
  if (!valid_player(g, player)) return false;
  const mtg_player_t* pl = &g->players[player];
  if (pl->life <= 0 || pl->poison >= MTG_POISON_LETHAL) return true;
  for (int j = 0; j < g->num_players; j++) {
    if (pl->commander[j] >= MTG_COMMANDER_LETHAL) return true;
  }
  return false;
}

int mtg_players_left(const mtg_game_t* g) {
  int n = 0;
  for (int i = 0; i < g->num_players; i++) n += !mtg_is_out(g, i);
  return n;
}

int mtg_save(const mtg_game_t* g, uint8_t* buf, int len) {
  if (len < MTG_SAVE_SIZE) return 0;
  int o = 0;
  buf[o++] = SAVE_MAGIC;
  buf[o++] = SAVE_VERSION;
  buf[o++] = g->num_players;
  buf[o++] = g->selected;
  buf[o++] = (uint8_t)(g->start_life & 0xFF);
  buf[o++] = (uint8_t)((g->start_life >> 8) & 0xFF);
  for (int i = 0; i < MTG_MAX_PLAYERS; i++) {
    const mtg_player_t* pl = &g->players[i];
    buf[o++] = (uint8_t)(pl->life & 0xFF);
    buf[o++] = (uint8_t)((pl->life >> 8) & 0xFF);
    buf[o++] = pl->poison;
    for (int j = 0; j < MTG_MAX_PLAYERS; j++) buf[o++] = pl->commander[j];
  }
  return o;
}

bool mtg_load(mtg_game_t* g, const uint8_t* buf, int len) {
  if (len < MTG_SAVE_SIZE || buf[0] != SAVE_MAGIC || buf[1] != SAVE_VERSION) return false;
  if (buf[2] < MTG_MIN_PLAYERS || buf[2] > MTG_MAX_PLAYERS || buf[3] >= buf[2]) return false;
  /* Only the header can be invalid, so decode in place from here on (a temp
   * struct copy would make the compiler emit memcpy, which apps don't link). */
  int o = 2;
  g->num_players = buf[o++];
  g->selected = buf[o++];
  g->start_life = (int16_t)(buf[o] | (buf[o + 1] << 8));
  o += 2;
  for (int i = 0; i < MTG_MAX_PLAYERS; i++) {
    mtg_player_t* pl = &g->players[i];
    pl->life = (int16_t)(buf[o] | (buf[o + 1] << 8));
    o += 2;
    pl->poison = buf[o++];
    for (int j = 0; j < MTG_MAX_PLAYERS; j++) pl->commander[j] = buf[o++];
  }
  return true;
}
