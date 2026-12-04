/* MTG life counter app for the seed OS (sticky_api v1).
 *
 * Screens: the board (one tile per player), a player's details (life, poison,
 * commander damage) and the menu (players, starting life, new game). Each
 * screen is one immediate-mode function used for drawing and for input
 * (sticky_ui.h). Game rules live in mtg_core.c.
 *
 * Input on the board: tap a tile to select it; on the selected tile the left
 * third is -1 and the right third +1; UP/DOWN are +1/-1 for the selected
 * player; swipe left/right selects the next/previous player; long press opens
 * the details; the Action button or the menu button opens the menu. */
#include <sticky_api.h>
#include <sticky_ui.h>

#include "mtg_core.h"
#include "strings.h"

enum { SCREEN_BOARD, SCREEN_DETAIL, SCREEN_MENU };

static const sticky_api_t* g_api;
static mtg_game_t g_game;
static int g_screen = SCREEN_BOARD;
static int g_detail_player;
static int g_menu_players = 4;
static int g_menu_life = 40;
static int g_dirty; /* unsaved changes */

#define BAR_H 56
#define PAD 8

/* ---- persistence ---- */

static void save(void) {
  uint8_t buf[MTG_SAVE_SIZE];
  if (mtg_save(&g_game, buf, (int)sizeof buf) > 0 && g_api->kv_set("game", buf, sizeof buf) == 0) g_dirty = 0;
}

static void load(void) {
  uint8_t buf[MTG_SAVE_SIZE];
  if (g_api->kv_get("game", buf, sizeof buf) != (int32_t)sizeof buf || !mtg_load(&g_game, buf, (int)sizeof buf))
    mtg_new_game(&g_game, 4, 40);
  g_menu_players = g_game.num_players;
  g_menu_life = g_game.start_life;
}

static void changed(void) {
  g_dirty = 1;
  g_api->request_redraw(STICKY_REDRAW_FAST);
}

static void go(int screen) {
  g_screen = screen;
  g_api->request_redraw(STICKY_REDRAW_FULL); /* screen change: clear ghosting */
}

static void player_name(char* buf, int cap, int p) {
  buf[0] = '\0';
  sui_cat(buf, cap, S_PLAYER_PREFIX);
  sui_cat_int(buf, cap, p + 1);
}

/* ---- board ---- */

/* Tiles per row for 2..5 players; landscape keeps rows short, portrait stacks. */
static const uint8_t kRowsLandscape[4][3] = {{2, 0, 0}, {3, 0, 0}, {2, 2, 0}, {3, 2, 0}};
static const uint8_t kRowsPortrait[4][3] = {{1, 1, 0}, {1, 1, 1}, {2, 2, 0}, {2, 2, 1}};

static void tile_rect(int p, int n, int32_t w, int32_t h, int32_t* rx, int32_t* ry, int32_t* rw, int32_t* rh) {
  const uint8_t* rows = (w >= h ? kRowsLandscape : kRowsPortrait)[n - MTG_MIN_PLAYERS];
  int nrows = 0, row = 0, col = p;
  while (nrows < 3 && rows[nrows]) nrows++;
  while (col >= rows[row]) col -= rows[row], row++;
  const int32_t area_h = h - BAR_H;
  *rh = area_h / nrows - PAD;
  *ry = BAR_H + row * (area_h / nrows) + PAD / 2;
  *rw = w / rows[row] - PAD;
  *rx = col * (w / rows[row]) + PAD / 2;
}

static void draw_tile(int p, int32_t x, int32_t y, int32_t w, int32_t h) {
  const mtg_player_t* pl = &g_game.players[p];
  const int sel = p == g_game.selected, out = mtg_is_out(&g_game, p);
  char buf[32];
  g_api->draw_rect(x, y, w, h, sel ? 7 : 2, 1);

  player_name(buf, sizeof buf, p);
  sui_text(STICKY_FONT_LARGE, x + 14, y + 10, buf, STICKY_TEXT_BOLD);
  if (out) sui_text(STICKY_FONT_LARGE, x + w - 14 - g_api->text_width(STICKY_FONT_LARGE, S_OUT, STICKY_TEXT_BOLD),
                    y + 10, S_OUT, STICKY_TEXT_BOLD);

  /* life, as large as the tile allows */
  const int32_t lh = g_api->line_height(STICKY_FONT_NORMAL);
  int32_t dh = (h - 2 * lh - 30) * 3 / 4;
  while (dh > 20 && sui_number_width(dh, pl->life) > w * 3 / 5) dh -= 4;
  const int32_t nw = sui_number_width(dh, pl->life);
  sui_number(x + (w - nw) / 2, y + (h - dh) / 2, dh, pl->life, 1);

  if (sel && !out) {
    const int32_t my = y + h / 2 - g_api->line_height(STICKY_FONT_LARGE) / 2;
    sui_text(STICKY_FONT_LARGE, x + 18, my, "-", STICKY_TEXT_BOLD);
    sui_text(STICKY_FONT_LARGE, x + w - 18 - g_api->text_width(STICKY_FONT_LARGE, "+", STICKY_TEXT_BOLD), my, "+",
             STICKY_TEXT_BOLD);
  }

  /* poison and the highest commander damage, when there is any */
  int cmd = 0;
  for (int s = 0; s < g_game.num_players; s++)
    if (pl->commander[s] > cmd) cmd = pl->commander[s];
  buf[0] = '\0';
  if (pl->poison) sui_cat(buf, sizeof buf, S_POISON " "), sui_cat_int(buf, sizeof buf, pl->poison);
  if (cmd) {
    if (buf[0]) sui_cat(buf, sizeof buf, "   ");
    sui_cat(buf, sizeof buf, "Cmd "), sui_cat_int(buf, sizeof buf, cmd);
  }
  if (buf[0]) sui_text_centered(STICKY_FONT_NORMAL, x + w / 2, y + h - lh - 10, buf, 0);
}

static void board(void) {
  const int32_t w = g_api->screen_width(), h = g_api->screen_height();
  const int n = g_game.num_players;
  if (sui_drawing()) {
    char buf[48];
  buf[0] = 0;
    sui_cat(buf, sizeof buf, "MTG · ");
    sui_cat_int(buf, sizeof buf, n);
    sui_cat(buf, sizeof buf, " " S_PLAYERS " · ");
    sui_cat_int(buf, sizeof buf, g_game.start_life);
    sui_text(STICKY_FONT_NORMAL, 14, (BAR_H - g_api->line_height(STICKY_FONT_NORMAL)) / 2, buf, STICKY_TEXT_BOLD);
  }
  if (sui_button(w - 150, 6, 142, BAR_H - 12, S_MENU, 0)) go(SCREEN_MENU);

  for (int p = 0; p < n; p++) {
    int32_t x, y, tw, th;
    tile_rect(p, n, w, h, &x, &y, &tw, &th);
    if (sui_drawing()) {
      draw_tile(p, x, y, tw, th);
    } else if (sui_long_in(x, y, tw, th)) {
      mtg_select(&g_game, p);
      g_detail_player = p;
      go(SCREEN_DETAIL);
    } else if (sui_tap_in(x, y, tw, th)) {
      if (p != g_game.selected) {
        mtg_select(&g_game, p);
      } else if (sui_tap_in(x, y, tw / 3, th)) {
        mtg_add_life(&g_game, p, -1);
      } else if (sui_tap_in(x + tw - tw / 3, y, tw / 3, th)) {
        mtg_add_life(&g_game, p, +1);
      }
      changed();
    }
  }
}

/* ---- player details ---- */

/* One row: label, value, and -/+ buttons with the given steps. Returns the delta tapped. */
static int stepper(int32_t y, int32_t w, const char* label, int value, int big_step) {
  const int32_t bh = 60, bw = 84;
  char num[12];
  num[0] = 0;
  sui_cat_int(num, sizeof num, value);
  sui_text(STICKY_FONT_LARGE, 20, y + (bh - g_api->line_height(STICKY_FONT_LARGE)) / 2, label, 0);
  int32_t x = w - 20 - bw;
  int delta = 0;
  if (big_step && sui_button(x, y, bw, bh, "+5", 0)) delta = big_step;
  if (big_step) x -= bw + 10;
  if (sui_button(x, y, bw, bh, "+1", 0)) delta = 1;
  x -= 110;
  sui_text_centered(STICKY_FONT_LARGE, x + 55, y + (bh - g_api->line_height(STICKY_FONT_LARGE)) / 2, num,
                    STICKY_TEXT_BOLD);
  x -= bw;
  if (sui_button(x, y, bw, bh, "-1", 0)) delta = -1;
  if (big_step) {
    x -= bw + 10;
    if (sui_button(x, y, bw, bh, "-5", 0)) delta = -big_step;
  }
  return delta;
}

static void detail(void) {
  const int32_t w = g_api->screen_width(), h = g_api->screen_height();
  const int p = g_detail_player;
  mtg_player_t* pl = &g_game.players[p];
  char buf[48];
  buf[0] = 0;
  player_name(buf, sizeof buf, p);
  sui_text(STICKY_FONT_LARGE, 20, 12, buf, STICKY_TEXT_BOLD);
  if (sui_button(w - 160, 6, 152, BAR_H - 12, S_DONE, SUI_BOLD)) go(SCREEN_BOARD);

  int32_t y = BAR_H + 10;
  const int32_t step = (h - y - 10) / (g_game.num_players + 1) < 72 ? (h - y - 10) / (g_game.num_players + 1) : 72;
  int d = stepper(y, w, S_LIFE, pl->life, 5);
  if (d) mtg_add_life(&g_game, p, d), changed();
  y += step;
  d = stepper(y, w, S_POISON, pl->poison, 0);
  if (d) mtg_add_poison(&g_game, p, d), changed();
  for (int s = 0; s < g_game.num_players; s++) {
    if (s == p) continue;
    y += step;
    buf[0] = '\0';
    sui_cat(buf, sizeof buf, S_COMMANDER_FROM " ");
    player_name(buf + sui_strlen(buf), (int)sizeof buf - sui_strlen(buf), s);
    d = stepper(y, w, buf, pl->commander[s], 0);
    if (d) mtg_add_commander(&g_game, p, s, d), changed();
  }
}

/* ---- menu ---- */

static void menu(void) {
  const int32_t w = g_api->screen_width(), h = g_api->screen_height();
  sui_text(STICKY_FONT_LARGE, 20, 12, S_MENU, STICKY_TEXT_BOLD);
  if (sui_button(w - 160, 6, 152, BAR_H - 12, S_BACK, 0)) go(SCREEN_BOARD);

  const int32_t bh = 70, bw = 100, gap = 14;
  int32_t y = BAR_H + 20;
  sui_text(STICKY_FONT_LARGE, 20, y + (bh - g_api->line_height(STICKY_FONT_LARGE)) / 2, S_PLAYERS, 0);
  for (int n = MTG_MIN_PLAYERS; n <= MTG_MAX_PLAYERS; n++) {
    char num[4];
  num[0] = 0;
    sui_cat_int(num, sizeof num, n);
    if (sui_button(w - 20 - (MTG_MAX_PLAYERS - n + 1) * (bw + gap) + gap, y, bw, bh, num,
                   n == g_menu_players ? SUI_SELECTED : 0)) {
      g_menu_players = n;
      g_api->request_redraw(STICKY_REDRAW_FAST);
    }
  }
  y += bh + 2 * gap;
  static const int kLives[] = {20, 30, 40};
  sui_text(STICKY_FONT_LARGE, 20, y + (bh - g_api->line_height(STICKY_FONT_LARGE)) / 2, S_START_LIFE, 0);
  for (int i = 0; i < 3; i++) {
    char num[4];
  num[0] = 0;
    sui_cat_int(num, sizeof num, kLives[i]);
    if (sui_button(w - 20 - (3 - i) * (bw + gap) + gap, y, bw, bh, num,
                   kLives[i] == g_menu_life ? SUI_SELECTED : 0)) {
      g_menu_life = kLives[i];
      g_api->request_redraw(STICKY_REDRAW_FAST);
    }
  }
  y += bh + 3 * gap;
  if (sui_button(20, y, w - 40, h - y - 20 < 90 ? h - y - 20 : 90, S_NEW_GAME, SUI_BOLD)) {
    mtg_new_game(&g_game, g_menu_players, g_menu_life);
    save();
    go(SCREEN_BOARD);
  }
}

static void screen(void) {
  switch (g_screen) {
    case SCREEN_DETAIL:
      detail();
      break;
    case SCREEN_MENU:
      menu();
      break;
    default:
      board();
  }
}

/* ---- app callbacks ---- */

static int mtg_start(void) {
  load();
  return 0;
}

static void mtg_resume(void) { go(g_screen); }

static void mtg_pause(void) {
  if (g_dirty) save();
}

static void mtg_event(const sticky_event_t* ev) {
  if (ev->type == STICKY_EV_BUTTON) {
    if (ev->code == STICKY_BTN_ACTION) {
      go(g_screen == SCREEN_BOARD ? SCREEN_MENU : SCREEN_BOARD);
      return;
    }
    const int d = ev->code == STICKY_BTN_UP ? 1 : -1;
    if (g_screen == SCREEN_DETAIL) mtg_add_life(&g_game, g_detail_player, d);
    else if (g_screen == SCREEN_BOARD) mtg_add_life_selected(&g_game, d);
    else return;
    changed();
    return;
  }
  if (ev->type == STICKY_EV_SWIPE && g_screen == SCREEN_BOARD &&
      (ev->code == STICKY_SWIPE_LEFT || ev->code == STICKY_SWIPE_RIGHT)) {
    const int n = g_game.num_players;
    mtg_select(&g_game, (g_game.selected + (ev->code == STICKY_SWIPE_LEFT ? 1 : n - 1)) % n);
    changed();
    return;
  }
  sui_begin(g_api, ev);
  screen();
}

static void mtg_draw(void) {
  sui_begin(g_api, 0);
  g_api->clear();
  screen();
}

static void mtg_save_now(void) {
  if (g_dirty) save();
}

static const sticky_app_t g_app = {
    .api_version = STICKY_API_VERSION,
    .name = "MTG",
    .on_start = mtg_start,
    .on_resume = mtg_resume,
    .on_pause = mtg_pause,
    .on_event = mtg_event,
    .on_draw = mtg_draw,
    .on_save = mtg_save_now,
};

STICKY_APP_ENTRY {
  g_api = api;
  if (api->version < 1 || api->size < sizeof(sticky_api_t)) return 0;
  return &g_app;
}
