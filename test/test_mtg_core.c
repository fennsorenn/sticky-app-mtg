/* Host-side unit tests for mtg_core (make test). */
#include <stdio.h>

#include "../src/mtg_core.h"

static int failures;
#define CHECK(cond)                                              \
  do {                                                           \
    if (!(cond)) {                                               \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
      failures++;                                                \
    }                                                            \
  } while (0)

static void test_new_game(void) {
  mtg_game_t g;
  mtg_new_game(&g, 5, 40);
  CHECK(g.num_players == 5);
  CHECK(g.selected == 0);
  for (int i = 0; i < 5; i++) CHECK(g.players[i].life == 40 && g.players[i].poison == 0);
  mtg_new_game(&g, 9, 20);
  CHECK(g.num_players == MTG_MAX_PLAYERS);
  mtg_new_game(&g, 1, 0);
  CHECK(g.num_players == MTG_MIN_PLAYERS && g.start_life == 1);
}

static void test_select_and_buttons(void) {
  mtg_game_t g;
  mtg_new_game(&g, 3, 20);
  mtg_select(&g, 2);
  CHECK(g.selected == 2);
  mtg_select(&g, 3); /* out of range for 3 players */
  CHECK(g.selected == 2);
  mtg_add_life_selected(&g, -1);
  mtg_add_life_selected(&g, -10);
  CHECK(g.players[2].life == 9);
  CHECK(g.players[0].life == 20);
}

static void test_life_bounds(void) {
  mtg_game_t g;
  mtg_new_game(&g, 2, 20);
  mtg_add_life(&g, 0, 20000);
  CHECK(g.players[0].life == MTG_LIFE_LIMIT);
  mtg_add_life(&g, 1, -20000);
  CHECK(g.players[1].life == -MTG_LIFE_LIMIT);
  mtg_add_life(&g, 7, 5); /* invalid player: no effect, no crash */
}

static void test_out_conditions(void) {
  mtg_game_t g;
  mtg_new_game(&g, 4, 40);
  CHECK(mtg_players_left(&g) == 4);
  mtg_add_life(&g, 0, -40);
  CHECK(mtg_is_out(&g, 0));
  mtg_add_poison(&g, 1, 9);
  CHECK(!mtg_is_out(&g, 1));
  mtg_add_poison(&g, 1, 1);
  CHECK(mtg_is_out(&g, 1));
  mtg_add_poison(&g, 2, -3);
  CHECK(g.players[2].poison == 0);
  CHECK(mtg_players_left(&g) == 2);
}

static void test_commander_damage(void) {
  mtg_game_t g;
  mtg_new_game(&g, 4, 40);
  mtg_add_commander(&g, 1, 0, 7);
  CHECK(g.players[1].commander[0] == 7);
  CHECK(g.players[1].life == 33); /* commander damage is also life loss */
  mtg_add_commander(&g, 1, 0, -3); /* undo */
  CHECK(g.players[1].commander[0] == 4 && g.players[1].life == 36);
  mtg_add_commander(&g, 1, 0, -10); /* clamp at 0 gives back only what was applied */
  CHECK(g.players[1].commander[0] == 0 && g.players[1].life == 40);
  mtg_add_commander(&g, 1, 1, 5); /* self damage ignored */
  CHECK(g.players[1].commander[1] == 0);
  mtg_add_commander(&g, 2, 3, 21);
  CHECK(mtg_is_out(&g, 2)); /* 21 from one commander, life still 19 */
  mtg_add_commander(&g, 3, 0, 20);
  mtg_add_commander(&g, 3, 1, 15);
  CHECK(g.players[3].life == 5);
  CHECK(!mtg_is_out(&g, 3)); /* 35 total, but lethal is per commander */
}

static void test_save_load(void) {
  mtg_game_t g, h;
  uint8_t buf[MTG_SAVE_SIZE];
  mtg_new_game(&g, 5, 40);
  mtg_select(&g, 4);
  mtg_add_life(&g, 3, -12);
  mtg_add_poison(&g, 2, 4);
  mtg_add_commander(&g, 1, 4, 9);
  CHECK(mtg_save(&g, buf, (int)sizeof buf) == MTG_SAVE_SIZE);
  CHECK(mtg_save(&g, buf, MTG_SAVE_SIZE - 1) == 0);
  mtg_new_game(&h, 2, 20);
  CHECK(mtg_load(&h, buf, (int)sizeof buf));
  CHECK(h.num_players == 5 && h.selected == 4 && h.start_life == 40);
  CHECK(h.players[3].life == 28 && h.players[2].poison == 4);
  CHECK(h.players[1].commander[4] == 9 && h.players[1].life == 31);
  buf[1] = 99; /* unknown version */
  mtg_new_game(&h, 2, 20);
  CHECK(!mtg_load(&h, buf, (int)sizeof buf));
  CHECK(h.num_players == 2); /* untouched on failure */
}

int main(void) {
  test_new_game();
  test_select_and_buttons();
  test_life_bounds();
  test_out_conditions();
  test_commander_damage();
  test_save_load();
  if (failures) {
    printf("%d check(s) failed\n", failures);
    return 1;
  }
  printf("mtg_core: all tests passed\n");
  return 0;
}
