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
  mtg_game_t g = {0};
  mtg_new_game(&g, 5, 40);
  CHECK(g.num_players == 5);
  CHECK(g.selected == 0);
  for (int i = 0; i < 5; i++) CHECK(g.players[i].life == 40 && g.players[i].counters[MTG_POISON] == 0);
  mtg_new_game(&g, 9, 20);
  CHECK(g.num_players == MTG_MAX_PLAYERS);
  mtg_new_game(&g, 1, 0);
  CHECK(g.num_players == MTG_MIN_PLAYERS && g.start_life == 1);
}

static void test_select_and_buttons(void) {
  mtg_game_t g = {0};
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
  mtg_game_t g = {0};
  mtg_new_game(&g, 2, 20);
  mtg_add_life(&g, 0, 20000);
  CHECK(g.players[0].life == MTG_LIFE_LIMIT);
  mtg_add_life(&g, 1, -20000);
  CHECK(g.players[1].life == -MTG_LIFE_LIMIT);
  mtg_add_life(&g, 7, 5); /* invalid player: no effect, no crash */
}

static void test_out_conditions(void) {
  mtg_game_t g = {0};
  mtg_new_game(&g, 4, 40);
  CHECK(mtg_players_left(&g) == 4);
  mtg_add_life(&g, 0, -40);
  CHECK(mtg_is_out(&g, 0));
  mtg_add_poison(&g, 1, 9);
  CHECK(!mtg_is_out(&g, 1));
  mtg_add_poison(&g, 1, 1);
  CHECK(mtg_is_out(&g, 1));
  mtg_add_poison(&g, 2, -3);
  CHECK(mtg_counter(&g, 2, MTG_POISON) == 0);
  CHECK(mtg_players_left(&g) == 2);
}

static void test_commander_damage(void) {
  mtg_game_t g = {0};
  mtg_new_game(&g, 4, 40);
  mtg_add_commander(&g, 1, 0, 7);
  CHECK(g.players[1].commander[0] == 7);
  CHECK(g.players[1].life == 33); /* commander damage is also life loss */
  mtg_add_commander(&g, 1, 0, -3); /* undo */
  CHECK(g.players[1].commander[0] == 4 && g.players[1].life == 36);
  mtg_add_commander(&g, 1, 0, -10); /* clamp at 0 gives back only what was applied */
  CHECK(g.players[1].commander[0] == 0 && g.players[1].life == 40);
  mtg_add_commander(&g, 1, 1, 5); /* own commander counts too */
  CHECK(g.players[1].commander[1] == 5 && g.players[1].life == 35);
  mtg_add_commander(&g, 1, 1, -5);
  mtg_add_commander(&g, 2, 3, 21);
  CHECK(mtg_is_out(&g, 2)); /* 21 from one commander, life still 19 */
  mtg_add_commander(&g, 3, 0, 20);
  mtg_add_commander(&g, 3, 1, 15);
  CHECK(g.players[3].life == 5);
  CHECK(!mtg_is_out(&g, 3)); /* 35 total, but lethal is per commander */
}

static void test_save_load(void) {
  mtg_game_t g = {0}, h = {0};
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
  CHECK(h.players[3].life == 28 && mtg_counter(&h, 2, MTG_POISON) == 4);
  CHECK(h.players[1].commander[4] == 9 && h.players[1].life == 31);
  buf[1] = 99; /* unknown version */
  mtg_new_game(&h, 2, 20);
  CHECK(!mtg_load(&h, buf, (int)sizeof buf));
  CHECK(h.num_players == 2); /* untouched on failure */
}

static void test_counters(void) {
  mtg_game_t g = {0};
  mtg_new_game(&g, 3, 40);
  mtg_add_counter(&g, 0, MTG_TAX, 1);
  mtg_add_counter(&g, 0, MTG_TAX, 2);
  CHECK(mtg_counter(&g, 0, MTG_TAX) == 6); /* steps of 2 */
  mtg_add_counter(&g, 0, MTG_TAX, -5);
  CHECK(mtg_counter(&g, 0, MTG_TAX) == 0);
  mtg_add_counter(&g, 1, MTG_SPEED, 9);
  CHECK(mtg_counter(&g, 1, MTG_SPEED) == 4); /* max speed */
  mtg_add_counter(&g, 2, MTG_RAD, 3);
  mtg_add_counter(&g, 2, MTG_ENERGY, -1);
  CHECK(mtg_counter(&g, 2, MTG_RAD) == 3 && mtg_counter(&g, 2, MTG_ENERGY) == 0);
  mtg_add_counter(&g, 2, MTG_NUM_COUNTERS, 1); /* invalid counter: ignored */
  mtg_add_counter(&g, 5, MTG_RAD, 1);          /* invalid player: ignored */
}

static void test_markers(void) {
  mtg_game_t g = {0};
  mtg_new_game(&g, 4, 40);
  CHECK(mtg_marker_holder(&g, MTG_MONARCH) == MTG_NOBODY);
  CHECK(mtg_pass_marker(&g, MTG_MONARCH, 1) == MTG_NOBODY);
  mtg_set_marker(&g, MTG_MONARCH, 3);
  CHECK(mtg_pass_marker(&g, MTG_MONARCH, 1) == 0); /* wraps around the table */
  CHECK(mtg_pass_marker(&g, MTG_MONARCH, -1) == 3);
  mtg_add_life(&g, 0, -40); /* player 0 out: skipped */
  CHECK(mtg_pass_marker(&g, MTG_MONARCH, 1) == 1);
  mtg_set_marker(&g, MTG_INITIATIVE, 1);
  CHECK(mtg_marker_holder(&g, MTG_INITIATIVE) == 1 && mtg_marker_holder(&g, MTG_MONARCH) == 1);
  mtg_set_marker(&g, MTG_INITIATIVE, 7); /* invalid: unchanged */
  CHECK(mtg_marker_holder(&g, MTG_INITIATIVE) == 1);
  mtg_set_marker(&g, MTG_INITIATIVE, MTG_NOBODY);
  CHECK(mtg_marker_holder(&g, MTG_INITIATIVE) == MTG_NOBODY);
  mtg_new_game(&g, 2, 20);
  mtg_set_marker(&g, MTG_MONARCH, 0);
  mtg_add_life(&g, 1, -20);
  CHECK(mtg_pass_marker(&g, MTG_MONARCH, 1) == 0); /* nobody else left */
}

static void test_save_load_v2(void) {
  mtg_game_t g = {0}, h = {0};
  uint8_t buf[MTG_SAVE_SIZE];
  mtg_new_game(&g, 4, 40);
  g.layout4 = MTG_LAYOUT4_1_2_1;
  mtg_set_marker(&g, MTG_INITIATIVE, 2);
  mtg_add_counter(&g, 3, MTG_SPEED, 2);
  mtg_add_counter(&g, 1, MTG_TAX, 2);
  CHECK(mtg_save(&g, buf, (int)sizeof buf) == MTG_SAVE_SIZE);
  mtg_new_game(&h, 2, 20);
  h.layout4 = MTG_LAYOUT4_2_2;
  CHECK(mtg_load(&h, buf, (int)sizeof buf));
  CHECK(h.layout4 == MTG_LAYOUT4_1_2_1);
  CHECK(mtg_marker_holder(&h, MTG_INITIATIVE) == 2 && mtg_marker_holder(&h, MTG_MONARCH) == MTG_NOBODY);
  CHECK(mtg_counter(&h, 3, MTG_SPEED) == 2 && mtg_counter(&h, 1, MTG_TAX) == 4);
  buf[8 + MTG_INITIATIVE] = 4; /* holder out of range for 4 players */
  CHECK(!mtg_load(&h, buf, (int)sizeof buf));
  /* new game keeps the layout */
  mtg_new_game(&g, 4, 40);
  CHECK(g.layout4 == MTG_LAYOUT4_1_2_1);
}

int main(void) {
  test_counters();
  test_markers();
  test_save_load_v2();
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
