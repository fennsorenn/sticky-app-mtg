/* MTG life counter app for the seed OS (sticky_api v1).
 *
 * The device lies flat in the middle of the table. Every player has a tile
 * facing them (drawn in a rotated sticky_ui frame); players are numbered
 * clockwise from the bottom-left seat.
 *
 * Screens: the board, a player's details (rotated like their tile) and the
 * menu. Each screen is one immediate-mode function used for drawing and for
 * input (sticky_ui.h). Game rules live in mtg_core.c.
 *
 * Board input:
 * - tap a tile to select the player; on the selected tile the left third is
 *   -1 life and the right third +1
 * - non-zero counters show as badges; tap a badge to select it, then UP/DOWN
 *   or a swipe up/down (as seen by that player) changes it
 * - a selected monarch/initiative badge: tap another tile to hand it over,
 *   UP/DOWN pass it around the table
 * - swipe up/down on a tile without a selected badge changes life
 * - long press opens the player's details; Action or the menu button the menu
 */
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

/* ---- seating ---- */

typedef struct seat {
  int16_t x, y, w, h;
  uint8_t rot; /* SUI_ROT_*: which screen edge the player sits at */
} seat_t;

/* 800x480 screen. A strip in the middle (y 214..266) holds the menu button.
 * Seats in player order, clockwise from the bottom-left. */
#define TOP_H 214
#define BOT_Y 266
static const seat_t kSeats2[] = {{0, BOT_Y, 800, TOP_H, SUI_ROT_0}, {0, 0, 800, TOP_H, SUI_ROT_180}};
static const seat_t kSeats3[] = {
    {0, BOT_Y, 400, TOP_H, SUI_ROT_0}, {0, 0, 800, TOP_H, SUI_ROT_180}, {400, BOT_Y, 400, TOP_H, SUI_ROT_0}};
static const seat_t kSeats4[] = {{0, BOT_Y, 400, TOP_H, SUI_ROT_0},
                                 {0, 0, 400, TOP_H, SUI_ROT_180},
                                 {400, 0, 400, TOP_H, SUI_ROT_180},
                                 {400, BOT_Y, 400, TOP_H, SUI_ROT_0}};
static const seat_t kSeats4Ends[] = {{190, BOT_Y, 420, TOP_H, SUI_ROT_0},
                                     {0, 0, 190, 480, SUI_ROT_90},
                                     {190, 0, 420, TOP_H, SUI_ROT_180},
                                     {610, 0, 190, 480, SUI_ROT_270}};
static const seat_t kSeats5[] = {{170, BOT_Y, 315, TOP_H, SUI_ROT_0},
                                 {0, 0, 170, 480, SUI_ROT_90},
                                 {170, 0, 315, TOP_H, SUI_ROT_180},
                                 {485, 0, 315, TOP_H, SUI_ROT_180},
                                 {485, BOT_Y, 315, TOP_H, SUI_ROT_0}};

static const seat_t* seat(int p) {
  switch (g_game.num_players) {
    case 2:
      return &kSeats2[p];
    case 3:
      return &kSeats3[p];
    case 4:
      return g_game.layout4 == MTG_LAYOUT4_1_2_1 ? &kSeats4Ends[p] : &kSeats4[p];
    default:
      return &kSeats5[p];
  }
}

/* The seat tables use an 800x480 table in the panel's native landscape. When
 * the host runs in portrait, the table is turned a quarter to match.
 * table_frame() selects it; returns its rotation. */
static int table_frame(void) {
  const int32_t sw = g_api->screen_width(), sh = g_api->screen_height();
  const int rot = sw < sh ? SUI_ROT_90 : SUI_ROT_0;
  sui_frame(0, 0, sw, sh, rot);
  return rot;
}

typedef struct rect {
  int32_t x, y, w, h;
} rect_t;

/* Rect spanned by two corner points, in either order. */
static rect_t span(int32_t ax, int32_t ay, int32_t bx, int32_t by) {
  rect_t r = {ax < bx ? ax : bx, ay < by ? ay : by, (ax < bx ? bx - ax : ax - bx) + 1,
              (ay < by ? by - ay : ay - by) + 1};
  return r;
}

/* Screen rect of p's seat, shrunk by inset. Leaves the table frame selected. */
static rect_t seat_screen(int p, int32_t inset) {
  const seat_t* s = seat(p);
  table_frame();
  int32_t ax, ay, bx, by;
  sui_to_screen(s->x + inset, s->y + inset, &ax, &ay);
  sui_to_screen(s->x + s->w - 1 - inset, s->y + s->h - 1 - inset, &bx, &by);
  return span(ax, ay, bx, by);
}

/* Rotation that faces the player at seat p. */
static int seat_rot(int p) { return (seat(p)->rot + table_frame()) & 3; }

/* Selects the frame of p's tile: the seat on screen, rotated to face p. */
static void seat_frame(int p) {
  const int rot = seat_rot(p);
  const rect_t r = seat_screen(p, 3);
  sui_frame(r.x, r.y, r.w, r.h, rot);
}

/* Pseudo-angle (0..3999) of a direction, counter-clockwise from "right",
 * with y pointing up. Monotonic in the real angle, no trig needed. */
static int32_t pseudo_angle(int32_t x, int32_t y) {
  if (y >= 0) return x >= 0 ? 1000 * y / (x + y) : 1000 + 1000 * -x / (-x + y);
  return x < 0 ? 2000 + 1000 * -y / (-x - y) : 3000 + 1000 * x / (x - y);
}

/* Opponents of p ordered as p sees them across the table, left to right. */
static int opponents_left_to_right(int p, int* out) {
  const seat_t* me = seat(p);
  const int32_t mx = me->x + me->w / 2, my = me->y + me->h / 2;
  int32_t key[MTG_MAX_PLAYERS];
  int n = 0;
  for (int s = 0; s < g_game.num_players; s++) {
    if (s == p) continue;
    const seat_t* o = seat(s);
    const int32_t dx = o->x + o->w / 2 - mx, dy = o->y + o->h / 2 - my;
    int32_t du, dv; /* direction in p's own view, v pointing down */
    switch (me->rot) {
      case SUI_ROT_90: du = dy, dv = -dx; break;
      case SUI_ROT_180: du = -dx, dv = -dy; break;
      case SUI_ROT_270: du = -dy, dv = dx; break;
      default: du = dx, dv = dy;
    }
    int32_t a = pseudo_angle(du, -dv); /* 2000 = left, 1000 = ahead, 0 = right */
    if (a > 3000) a -= 4000;           /* behind-right sorts last */
    int i = n++;
    for (; i > 0 && key[i - 1] < a; i--) key[i] = key[i - 1], out[i] = out[i - 1];
    key[i] = a, out[i] = s;
  }
  return n;
}

/* ---- badges ---- */

enum { BADGE_NONE, BADGE_COUNTER, BADGE_CMD, BADGE_MARKER };

/* The selected badge (board only, not saved). */
static int g_sel_kind = BADGE_NONE, g_sel_idx, g_sel_player;

static const char* const kCounterNames[MTG_NUM_COUNTERS] = {S_POISON, S_TAX,   S_SPEED,
                                                            S_ENERGY, S_EXPERIENCE, S_RAD};
static const char* const kMarkerNames[MTG_NUM_MARKERS] = {S_MONARCH, S_INITIATIVE};

typedef struct badge {
  uint8_t kind, idx;
  int16_t x, y, w;
  char label[24];
} badge_t;

#define BADGE_H 38
#define BADGE_GAP 6
#define TILE_PAD 10
#define BADGE_FONT STICKY_FONT_NORMAL

static int badge_selected(int p, const badge_t* b) {
  return g_sel_kind == b->kind && g_sel_idx == b->idx && g_sel_player == p;
}

static void clear_badge(void) { g_sel_kind = BADGE_NONE; }

/* Places badges in rows of width w starting at y, growing down (dir 1) or up
 * (dir -1). Returns the number of rows used. */
static int flow(badge_t* b, int n, int32_t x0, int32_t w, int32_t y, int dir) {
  int rows = n ? 1 : 0;
  int32_t x = x0;
  for (int i = 0; i < n; i++) {
    b[i].w = (int16_t)(g_api->text_width(BADGE_FONT, b[i].label, STICKY_TEXT_BOLD) + 20);
    if (x > x0 && x + b[i].w > x0 + w) x = x0, y += dir * (BADGE_H + BADGE_GAP), rows++;
    b[i].x = (int16_t)x, b[i].y = (int16_t)y;
    x += b[i].w + BADGE_GAP;
  }
  return rows;
}

/* Collects the tile's badges: commander damage (top, ordered by seating) and
 * counters and markers (bottom). Returns the count; *top_n of them are top. */
static int collect_badges(int p, badge_t* b, int* top_n) {
  const mtg_player_t* pl = &g_game.players[p];
  int n = 0, opp[MTG_MAX_PLAYERS];
  int nopp = opponents_left_to_right(p, opp);
  opp[nopp++] = p; /* own commander last */
  for (int i = 0; i < nopp; i++) {
    if (!pl->commander[opp[i]]) continue;
    b[n].kind = BADGE_CMD, b[n].idx = (uint8_t)opp[i];
    player_name(b[n].label, sizeof b[n].label, opp[i]);
    sui_cat(b[n].label, sizeof b[n].label, ": ");
    sui_cat_int(b[n].label, sizeof b[n].label, pl->commander[opp[i]]);
    n++;
  }
  *top_n = n;
  for (int c = 0; c < MTG_NUM_COUNTERS; c++) {
    if (!pl->counters[c]) continue;
    b[n].kind = BADGE_COUNTER, b[n].idx = (uint8_t)c;
    b[n].label[0] = '\0';
    sui_cat(b[n].label, sizeof b[n].label, kCounterNames[c]);
    sui_cat(b[n].label, sizeof b[n].label, " ");
    sui_cat_int(b[n].label, sizeof b[n].label, pl->counters[c]);
    n++;
  }
  for (int m = 0; m < MTG_NUM_MARKERS; m++) {
    if (mtg_marker_holder(&g_game, (mtg_marker_t)m) != p) continue;
    b[n].kind = BADGE_MARKER, b[n].idx = (uint8_t)m;
    b[n].label[0] = '\0';
    sui_cat(b[n].label, sizeof b[n].label, kMarkerNames[m]);
    n++;
  }
  return n;
}

/* Changes the selected badge's value by one step (UP/DOWN, swipe). */
static void step_badge(int dir) {
  const int p = g_sel_player;
  switch (g_sel_kind) {
    case BADGE_COUNTER:
      mtg_add_counter(&g_game, p, (mtg_counter_t)g_sel_idx, dir);
      if (!mtg_counter(&g_game, p, (mtg_counter_t)g_sel_idx)) clear_badge(); /* badge is gone */
      break;
    case BADGE_CMD:
      mtg_add_commander(&g_game, p, g_sel_idx, dir);
      if (!g_game.players[p].commander[g_sel_idx]) clear_badge();
      break;
    case BADGE_MARKER:
      /* the badge travels with the marker and stays selected */
      g_sel_player = mtg_pass_marker(&g_game, (mtg_marker_t)g_sel_idx, dir);
      mtg_select(&g_game, g_sel_player);
      break;
    default:
      return;
  }
  changed();
}

/* ---- board ---- */

static void tile(int p) {
  seat_frame(p);
  const int32_t w = sui_width(), h = sui_height();
  const mtg_player_t* pl = &g_game.players[p];
  const int sel = p == g_game.selected, out = mtg_is_out(&g_game, p);
  char name[8];
  player_name(name, sizeof name, p);

  /* layout, identical in both passes */
  badge_t b[MTG_MAX_PLAYERS + MTG_NUM_COUNTERS + MTG_NUM_MARKERS];
  int top_n;
  const int n = collect_badges(p, b, &top_n);
  const int32_t name_w = g_api->text_width(STICKY_FONT_LARGE, name, STICKY_TEXT_BOLD) + 16;
  const int top_rows = top_n ? flow(b, top_n, TILE_PAD + name_w, w - 2 * TILE_PAD - name_w, TILE_PAD, 1) : 1;
  const int bot_rows = flow(b + top_n, n - top_n, TILE_PAD, w - 2 * TILE_PAD, h - TILE_PAD - BADGE_H, -1);
  const int32_t num_top = TILE_PAD + top_rows * (BADGE_H + BADGE_GAP);
  const int32_t num_bot = h - TILE_PAD - bot_rows * (BADGE_H + BADGE_GAP);

  if (sui_drawing()) {
    sui_rect(0, 0, w, h, sel ? 6 : 2, 1);
    sui_text(STICKY_FONT_LARGE, TILE_PAD, TILE_PAD + (BADGE_H - g_api->line_height(STICKY_FONT_LARGE)) / 2, name,
             STICKY_TEXT_BOLD);
    for (int i = 0; i < n; i++) {
      const int bs = badge_selected(p, &b[i]);
      if (bs) sui_fill(b[i].x, b[i].y, b[i].w, BADGE_H, 1);
      else sui_rect(b[i].x, b[i].y, b[i].w, BADGE_H, 2, 1);
      sui_text(BADGE_FONT, b[i].x + 10, b[i].y + (BADGE_H - g_api->line_height(BADGE_FONT)) / 2, b[i].label,
               STICKY_TEXT_BOLD | (bs ? STICKY_TEXT_WHITE : 0u));
    }
    /* life, as large as the space allows */
    int32_t dh = num_bot - num_top - 8;
    if (dh > 150) dh = 150;
    while (dh > 16 && sui_number_width(dh, pl->life) > w * 3 / 5) dh -= 4;
    if (dh >= 16) {
      const int32_t nw = sui_number_width(dh, pl->life);
      sui_number((w - nw) / 2, num_top + (num_bot - num_top - dh) / 2, dh, pl->life, 1);
    }
    if (out) {
      const int32_t ow = g_api->text_width(STICKY_FONT_LARGE, S_OUT, STICKY_TEXT_BOLD);
      sui_fill(w - TILE_PAD - ow - 16, num_top, ow + 16, BADGE_H, 1);
      sui_text(STICKY_FONT_LARGE, w - TILE_PAD - ow - 8, num_top + (BADGE_H - g_api->line_height(STICKY_FONT_LARGE)) / 2,
               S_OUT, STICKY_TEXT_BOLD | STICKY_TEXT_WHITE);
    }
    if (sel && g_sel_kind == BADGE_NONE) {
      const int32_t my = (num_top + num_bot - g_api->line_height(STICKY_FONT_LARGE)) / 2;
      sui_text(STICKY_FONT_LARGE, TILE_PAD + 10, my, "-", STICKY_TEXT_BOLD);
      sui_text(STICKY_FONT_LARGE, w - TILE_PAD - 10 - g_api->text_width(STICKY_FONT_LARGE, "+", STICKY_TEXT_BOLD), my,
               "+", STICKY_TEXT_BOLD);
    }
    return;
  }

  /* input pass */
  if (sui_long_in(0, 0, w, h)) {
    mtg_select(&g_game, p);
    clear_badge();
    g_detail_player = p;
    go(SCREEN_DETAIL);
    return;
  }
  const int swipe = sui_swipe_in(0, 0, w, h);
  if (swipe == STICKY_SWIPE_UP || swipe == STICKY_SWIPE_DOWN) {
    const int d = swipe == STICKY_SWIPE_UP ? 1 : -1;
    if (g_sel_kind != BADGE_NONE && g_sel_player == p) {
      step_badge(d);
    } else {
      clear_badge();
      mtg_select(&g_game, p);
      mtg_add_life(&g_game, p, d);
      changed();
    }
    return;
  }
  if (!sui_tap_in(0, 0, w, h)) return;

  /* a selected marker goes to the player whose tile is tapped */
  if (g_sel_kind == BADGE_MARKER && g_sel_player != p) {
    mtg_set_marker(&g_game, (mtg_marker_t)g_sel_idx, p);
    clear_badge();
    mtg_select(&g_game, p);
    changed();
    return;
  }
  for (int i = 0; i < n; i++) {
    if (!sui_tap_in(b[i].x, b[i].y, b[i].w, BADGE_H)) continue;
    if (badge_selected(p, &b[i])) {
      clear_badge();
    } else {
      g_sel_kind = b[i].kind, g_sel_idx = b[i].idx, g_sel_player = p;
      mtg_select(&g_game, p);
    }
    changed();
    return;
  }
  if (g_sel_kind != BADGE_NONE) {
    clear_badge(); /* first tap elsewhere only drops the badge selection */
    mtg_select(&g_game, p);
  } else if (p != g_game.selected) {
    mtg_select(&g_game, p);
  } else if (sui_tap_in(0, 0, w / 3, h)) {
    mtg_add_life(&g_game, p, -1);
  } else if (sui_tap_in(w - w / 3, 0, w / 3, h)) {
    mtg_add_life(&g_game, p, +1);
  }
  changed();
}

static void board(void) {
  for (int p = 0; p < g_game.num_players; p++) tile(p);
  table_frame();
  if (sui_button(340, TOP_H + 7, 120, BOT_Y - TOP_H - 14, S_MENU, 0)) {
    clear_badge();
    go(SCREEN_MENU);
  }
}

/* ---- player details (rotated like the player's tile) ---- */

#define ROW_GAP 6

/* One row: label, value, and -/+ buttons (+-big too, if big). Returns the delta tapped. */
static int stepper(int32_t x, int32_t y, int32_t w, int32_t h, const char* label, int value, int big) {
  const int32_t bw = h + 6, vw = 64;
  char num[12];
  num[0] = '\0';
  sui_cat_int(num, sizeof num, value);
  int32_t bx = x + w - bw;
  int delta = 0;
  if (big) {
    if (sui_button(bx, y, bw, h, "+5", 0)) delta = big;
    bx -= bw + ROW_GAP;
  }
  if (sui_button(bx, y, bw, h, "+1", 0)) delta = 1;
  bx -= vw;
  sui_text_centered(STICKY_FONT_LARGE, bx + vw / 2, y + (h - g_api->line_height(STICKY_FONT_LARGE)) / 2, num,
                    STICKY_TEXT_BOLD);
  bx -= bw;
  if (sui_button(bx, y, bw, h, "-1", 0)) delta = -1;
  if (big) {
    bx -= bw + ROW_GAP;
    if (sui_button(bx, y, bw, h, "-5", 0)) delta = -big;
  }
  const int32_t font =
      g_api->text_width(STICKY_FONT_LARGE, label, 0) <= bx - x - 8 ? STICKY_FONT_LARGE : STICKY_FONT_NORMAL;
  sui_text(font, x, y + (h - g_api->line_height(font)) / 2, label, 0);
  return delta;
}

/* One cell of the commander damage map: damage to p from s's commander. */
static void cmd_cell(int p, int s, rect_t r) {
  char name[8];
  player_name(name, sizeof name, s);
  sui_rect(r.x, r.y, r.w, r.h, s == p ? 5 : 2, 1); /* own seat: bold */
  int32_t ax = r.x + 4, ay = r.y + 26, aw = r.w - 8, ah = r.h - 30;
  if (r.h < 80) { /* thin cell: name left of the buttons */
    const int32_t nw = g_api->text_width(STICKY_FONT_NORMAL, name, STICKY_TEXT_BOLD) + 16;
    sui_text(STICKY_FONT_NORMAL, r.x + 8, r.y + (r.h - g_api->line_height(STICKY_FONT_NORMAL)) / 2, name,
             STICKY_TEXT_BOLD);
    ax += nw, aw -= nw, ay = r.y + 4, ah = r.h - 8;
  } else {
    sui_text(STICKY_FONT_NORMAL, r.x + 8, r.y + 4, name, STICKY_TEXT_BOLD);
  }
  const int value = g_game.players[p].commander[s];
  char num[8];
  num[0] = '\0';
  sui_cat_int(num, sizeof num, value);
  const int32_t lh = g_api->line_height(STICKY_FONT_LARGE);
  int d = 0;
  if (aw >= ah) { /* - value + in a row */
    const int32_t bw = ah < aw / 3 ? ah : aw / 3;
    if (sui_button(ax, ay, bw, ah, "-", 0)) d = -1;
    if (sui_button(ax + aw - bw, ay, bw, ah, "+", 0)) d = 1;
    sui_text_centered(STICKY_FONT_LARGE, ax + aw / 2, ay + (ah - lh) / 2, num, STICKY_TEXT_BOLD);
  } else { /* + over value over - */
    const int32_t bh = aw < ah / 3 ? aw : ah / 3;
    if (sui_button(ax, ay, aw, bh, "+", 0)) d = 1;
    if (sui_button(ax, ay + ah - bh, aw, bh, "-", 0)) d = -1;
    sui_text_centered(STICKY_FONT_LARGE, ax + aw / 2, ay + (ah - lh) / 2, num, STICKY_TEXT_BOLD);
  }
  if (d) mtg_add_commander(&g_game, p, s, d), changed();
}

static void detail(void) {
  const int p = g_detail_player, n = g_game.num_players;
  /* all seats on screen, before selecting this screen's frame */
  rect_t seats[MTG_MAX_PLAYERS];
  for (int s = 0; s < n; s++) seats[s] = seat_screen(s, 0);
  const int rot = seat_rot(p);
  sui_frame(0, 0, g_api->screen_width(), g_api->screen_height(), rot);
  const int32_t w = sui_width(), h = sui_height();
  char buf[32];
  player_name(buf, sizeof buf, p);
  sui_text(STICKY_FONT_LARGE, 20, 14, buf, STICKY_TEXT_BOLD);
  if (sui_button(w - 160, 6, 152, 46, S_DONE, SUI_BOLD)) go(SCREEN_BOARD);

  /* life + counters in rows; commander damage as a map of the table seen from
   * this player's seat; marker buttons below the map */
  const int rows1 = 1 + MTG_NUM_COUNTERS;
  const int two_cols = w > h;
  const int32_t top = 60, col_w = two_cols ? (w - 60) / 2 : w - 40;
  /* portrait: rows stay compact so the map gets the height */
  int32_t rh = two_cols ? (h - top - 10) / rows1 - ROW_GAP : 50;
  if (rh > 64) rh = 64;

  int32_t x = 20, y = top;
  int d = stepper(x, y, col_w, rh, S_LIFE, g_game.players[p].life, 5);
  if (d) mtg_add_life(&g_game, p, d), changed();
  for (int c = 0; c < MTG_NUM_COUNTERS; c++) {
    y += rh + ROW_GAP;
    d = stepper(x, y, col_w, rh, kCounterNames[c], mtg_counter(&g_game, p, (mtg_counter_t)c), 0);
    if (d) mtg_add_counter(&g_game, p, (mtg_counter_t)c, d), changed();
  }
  if (two_cols) x = 40 + col_w, y = top;
  else y += rh + ROW_GAP + 4;

  const int32_t lh = g_api->line_height(STICKY_FONT_NORMAL);
  sui_text(STICKY_FONT_NORMAL, x, y, S_CMD_DAMAGE, STICKY_TEXT_BOLD);
  const int32_t my = y + lh + 4, mh = h - 10 - rh - ROW_GAP - my;
  for (int s = 0; s < n; s++) {
    /* seat corners in this screen's frame, scaled into the map */
    int32_t u0, v0, u1, v1;
    sui_to_local(seats[s].x, seats[s].y, &u0, &v0);
    sui_to_local(seats[s].x + seats[s].w - 1, seats[s].y + seats[s].h - 1, &u1, &v1);
    rect_t c = span(x + u0 * col_w / w, my + v0 * mh / h, x + u1 * col_w / w, my + v1 * mh / h);
    c.x += 3, c.y += 3, c.w -= 6, c.h -= 6;
    cmd_cell(p, s, c);
  }

  /* markers: tap to take, tap again to drop */
  y = h - 10 - rh;
  const int32_t mw = (col_w - ROW_GAP) / 2;
  for (int m = 0; m < MTG_NUM_MARKERS; m++) {
    const int held = mtg_marker_holder(&g_game, (mtg_marker_t)m) == p;
    if (sui_button(x + m * (mw + ROW_GAP), y, mw, rh, kMarkerNames[m], held ? SUI_SELECTED : 0)) {
      mtg_set_marker(&g_game, (mtg_marker_t)m, held ? MTG_NOBODY : p);
      changed();
    }
  }
}

/* ---- menu ---- */

static void option_row(int32_t y, int32_t w, int32_t bh, const char* label) {
  sui_text(STICKY_FONT_LARGE, 20, y + (bh - g_api->line_height(STICKY_FONT_LARGE)) / 2, label, 0);
  (void)w;
}

static void menu(void) {
  table_frame();
  const int32_t w = sui_width(), h = sui_height();
  sui_text(STICKY_FONT_LARGE, 20, 14, S_MENU, STICKY_TEXT_BOLD);
  if (sui_button(w - 160, 6, 152, 46, S_BACK, 0)) go(SCREEN_BOARD);

  const int32_t bh = 62, bw = 100, gap = 14;
  int32_t y = 72;
  option_row(y, w, bh, S_PLAYERS);
  for (int n = MTG_MIN_PLAYERS; n <= MTG_MAX_PLAYERS; n++) {
    char num[4];
    num[0] = '\0';
    sui_cat_int(num, sizeof num, n);
    if (sui_button(w - 20 - (MTG_MAX_PLAYERS - n + 1) * (bw + gap) + gap, y, bw, bh, num,
                   n == g_menu_players ? SUI_SELECTED : 0)) {
      g_menu_players = n;
      g_api->request_redraw(STICKY_REDRAW_FAST);
    }
  }
  y += bh + gap;
  static const int kLives[] = {20, 30, 40};
  option_row(y, w, bh, S_START_LIFE);
  for (int i = 0; i < 3; i++) {
    char num[4];
    num[0] = '\0';
    sui_cat_int(num, sizeof num, kLives[i]);
    if (sui_button(w - 20 - (3 - i) * (bw + gap) + gap, y, bw, bh, num, kLives[i] == g_menu_life ? SUI_SELECTED : 0)) {
      g_menu_life = kLives[i];
      g_api->request_redraw(STICKY_REDRAW_FAST);
    }
  }
  y += bh + gap;
  /* seating applies right away, also to a running game */
  option_row(y, w, bh, S_SEATING4);
  static const char* const kLayouts[] = {"2-2", "1-2-1"};
  const int32_t lw = 2 * bw + gap;
  for (int i = 0; i < 2; i++) {
    if (sui_button(w - 20 - (2 - i) * (lw + gap) + gap, y, lw, bh, kLayouts[i],
                   g_game.layout4 == i ? SUI_SELECTED : 0)) {
      g_game.layout4 = (uint8_t)i;
      changed();
    }
  }
  y += bh + 2 * gap;
  if (sui_button(20, y, w - 40, h - y - 20 < 90 ? h - y - 20 : 90, S_NEW_GAME, SUI_BOLD)) {
    mtg_new_game(&g_game, g_menu_players, g_menu_life);
    clear_badge();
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
      clear_badge();
      go(g_screen == SCREEN_BOARD ? SCREEN_MENU : SCREEN_BOARD);
      return;
    }
    const int d = ev->code == STICKY_BTN_UP ? 1 : -1;
    if (g_screen == SCREEN_DETAIL) {
      mtg_add_life(&g_game, g_detail_player, d);
      changed();
    } else if (g_screen == SCREEN_BOARD) {
      if (g_sel_kind != BADGE_NONE) {
        step_badge(d);
      } else {
        mtg_add_life_selected(&g_game, d);
        changed();
      }
    }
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
