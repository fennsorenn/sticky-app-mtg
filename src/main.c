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
 * - non-zero counters show as badges; tap a badge to select it, then UP/DOWN,
 *   a swipe up/down (as seen by that player) or a circle (clockwise = up)
 *   changes it. Gestures work anywhere on the screen; with two fingers
 *   they step by 10
 * - a selected monarch/initiative badge: tap another tile to hand it over,
 *   UP/DOWN pass it around the table
 * - without a selected badge they change the selected player's life
 * - long press opens the player's details; Action or the menu button the menu
 */
#include <stddef.h>
#include <sticky_api.h>
#include <sticky_ui.h>

#include "icons.h"
#include "mtg_core.h"
#include "strings.h"
#include "icon.h"

enum { SCREEN_BOARD, SCREEN_DETAIL, SCREEN_MENU };

static const sticky_api_t* g_api;
static mtg_game_t g_game;
static int g_screen = SCREEN_BOARD;
static int g_detail_player;
static int g_menu_players = 4;
static int g_menu_life = 40;
static int g_dirty; /* unsaved changes */

/* Player names typed on the OS keyboard; empty = the default "S1".."S5".
 * Kept apart from the game, so a new game keeps them. */
#define NAME_MAX 16 /* bytes of UTF-8 */
static char g_names[MTG_MAX_PLAYERS][NAME_MAX + 1];
static int g_rename_player = -1;

/* Picked at random on a new game and marked on its tile until the next input. */
static int g_start_player = -1;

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
  const int names_ok = g_api->kv_get("names", g_names, sizeof g_names) == (int32_t)sizeof g_names;
  for (int p = 0; p < MTG_MAX_PLAYERS; p++) {
    if (!names_ok) g_names[p][0] = '\0';
    g_names[p][NAME_MAX] = '\0';
  }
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
  if (g_names[p][0]) {
    sui_cat(buf, cap, g_names[p]);
    return;
  }
  sui_cat(buf, cap, S_PLAYER_PREFIX);
  sui_cat_int(buf, cap, p + 1);
}

/* The keyboard functions were appended to the API: only newer hosts have them. */
static int has_keyboard(void) {
  return g_api->size >= offsetof(sticky_api_t, text_result) + sizeof(g_api->text_result) && g_api->text_input;
}

static void rename_player(int p, int quarter_turns) {
  if (!has_keyboard()) return;
  if (g_api->text_input(S_NAME, g_names[p], NAME_MAX, (uint32_t)quarter_turns) == 0) g_rename_player = p;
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

/* All seats as player p sees the screen from their seat: rects in p's view
 * coordinates (*vw x *vh). Changes the current frame. */
static void view_seats(int p, rect_t* out, int32_t* vw, int32_t* vh) {
  const int n = g_game.num_players;
  rect_t scr[MTG_MAX_PLAYERS];
  for (int s = 0; s < n; s++) scr[s] = seat_screen(s, 0);
  const int rot = seat_rot(p);
  sui_frame(0, 0, g_api->screen_width(), g_api->screen_height(), rot);
  *vw = sui_width(), *vh = sui_height();
  for (int s = 0; s < n; s++) {
    int32_t u0, v0, u1, v1;
    sui_to_local(scr[s].x, scr[s].y, &u0, &v0);
    sui_to_local(scr[s].x + scr[s].w - 1, scr[s].y + scr[s].h - 1, &u1, &v1);
    out[s] = span(u0, v0, u1, v1);
  }
}

/* Compresses one axis of the view into schematic units: every interval
 * between seat edges where a seat starts or ends counts 10 units, the rest
 * (the strip around the menu button) 2, whatever its size on screen. */
static void compress_axis(rect_t* r, int n, int horizontal) {
  int32_t b[2 * MTG_MAX_PLAYERS], nb = 0;
  for (int i = 0; i < n; i++) {
    const int32_t lo = horizontal ? r[i].x : r[i].y, hi = lo + (horizontal ? r[i].w : r[i].h);
    for (int k = 0; k < 2; k++) {
      const int32_t v = k ? hi : lo;
      int j = 0;
      while (j < nb && b[j] != v) j++;
      if (j == nb) b[nb++] = v;
    }
  }
  for (int i = 1; i < nb; i++) /* sort */
    for (int j = i; j > 0 && b[j - 1] > b[j]; j--) {
      const int32_t t = b[j];
      b[j] = b[j - 1], b[j - 1] = t;
    }
  int32_t pos[2 * MTG_MAX_PLAYERS];
  pos[0] = 0;
  for (int k = 0; k + 1 < nb; k++) {
    int big = 0;
    for (int i = 0; i < n; i++) {
      const int32_t lo = horizontal ? r[i].x : r[i].y, hi = lo + (horizontal ? r[i].w : r[i].h);
      big |= lo == b[k] || hi == b[k + 1];
    }
    pos[k + 1] = pos[k] + (big ? 10 : 2);
  }
  for (int i = 0; i < n; i++) {
    int32_t* lo = horizontal ? &r[i].x : &r[i].y;
    int32_t* len = horizontal ? &r[i].w : &r[i].h;
    const int32_t hi = *lo + *len;
    int a = 0, z = 0;
    while (b[a] != *lo) a++;
    while (b[z] != hi) z++;
    *lo = pos[a], *len = pos[z] - pos[a];
  }
}

/* The seats as p sees them, as a schematic in units (*gw x *gh): rows and
 * columns of players are equally big. Changes the current frame. */
static void schematic(int p, rect_t* out, int32_t* gw, int32_t* gh) {
  int32_t vw, vh;
  view_seats(p, out, &vw, &vh);
  const int n = g_game.num_players;
  compress_axis(out, n, 1);
  compress_axis(out, n, 0);
  *gw = *gh = 0;
  for (int i = 0; i < n; i++) {
    if (out[i].x + out[i].w > *gw) *gw = out[i].x + out[i].w;
    if (out[i].y + out[i].h > *gh) *gh = out[i].y + out[i].h;
  }
}

/* A view rect scaled into the map rect m, shrunk by gap on each side. */
static rect_t map_cell(rect_t v, int32_t vw, int32_t vh, rect_t m, int32_t gap) {
  rect_t c = span(m.x + v.x * m.w / vw, m.y + v.y * m.h / vh, m.x + (v.x + v.w) * m.w / vw - 1,
                  m.y + (v.y + v.h) * m.h / vh - 1);
  c.x += gap, c.y += gap, c.w -= 2 * gap, c.h -= 2 * gap;
  return c;
}

/* ---- detail selection ---- */

/* The value UP/DOWN and gestures change on the details screen. */
enum { DSEL_LIFE, DSEL_COUNTER, DSEL_CMD };
static int g_dsel_kind = DSEL_LIFE, g_dsel_idx;

static void open_detail(int p) {
  g_detail_player = p;
  g_dsel_kind = DSEL_LIFE;
  go(SCREEN_DETAIL);
}

/* ---- badges ---- */

enum { BADGE_NONE, BADGE_COUNTER, BADGE_CMD, BADGE_MARKER };

/* The selected badge (board only, not saved). */
static int g_sel_kind = BADGE_NONE, g_sel_idx, g_sel_player;

static const char* const kCounterNames[MTG_NUM_COUNTERS] = {S_POISON, S_TAX,   S_SPEED,
                                                            S_ENERGY, S_EXPERIENCE, S_RAD};
static const char* const kMarkerNames[MTG_NUM_MARKERS] = {S_MONARCH, S_INITIATIVE};
static const uint32_t* const kCounterIcons[MTG_NUM_COUNTERS] = {kIconPoison, kIconTax,        kIconSpeed,
                                                                kIconEnergy, kIconExperience, kIconRad};
static const uint32_t* const kMarkerIcons[MTG_NUM_MARKERS] = {kIconMonarch, kIconInitiative};

typedef struct badge {
  uint8_t kind, idx;
  int16_t x, y, w;
  const uint32_t* icon;
  char label[8]; /* the number, empty for markers */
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
    b[i].w = (int16_t)(8 + ICON_SIZE + 8 +
                       (b[i].label[0] ? g_api->text_width(BADGE_FONT, b[i].label, STICKY_TEXT_BOLD) + 6 : 0));
    if (x > x0 && x + b[i].w > x0 + w) x = x0, y += dir * (BADGE_H + BADGE_GAP), rows++;
    b[i].x = (int16_t)x, b[i].y = (int16_t)y;
    x += b[i].w + BADGE_GAP;
  }
  return rows;
}

/* Collects the tile's badges: counters and markers. Returns the count.
 * (Commander damage has its own small map on the tile.) */
static int collect_badges(int p, badge_t* b) {
  const mtg_player_t* pl = &g_game.players[p];
  int n = 0;
  for (int c = 0; c < MTG_NUM_COUNTERS; c++) {
    if (!pl->counters[c]) continue;
    b[n].kind = BADGE_COUNTER, b[n].idx = (uint8_t)c, b[n].icon = kCounterIcons[c];
    b[n].label[0] = '\0';
    sui_cat_int(b[n].label, sizeof b[n].label, pl->counters[c]);
    n++;
  }
  for (int m = 0; m < MTG_NUM_MARKERS; m++) {
    if (mtg_marker_holder(&g_game, (mtg_marker_t)m) != p) continue;
    b[n].kind = BADGE_MARKER, b[n].idx = (uint8_t)m, b[n].icon = kMarkerIcons[m];
    b[n].label[0] = '\0';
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
      break;
    case BADGE_MARKER:
      /* the badge travels with the marker and stays selected */
      g_sel_player = mtg_pass_marker(&g_game, (mtg_marker_t)g_sel_idx, dir > 0 ? 1 : -1); /* one seat */
      mtg_select(&g_game, g_sel_player);
      break;
    default:
      return;
  }
  changed();
}

/* ---- board ---- */

static void tile(int p) {
  const int np = g_game.num_players;
  rect_t view[MTG_MAX_PLAYERS];
  int32_t vw, vh;
  schematic(p, view, &vw, &vh);
  seat_frame(p);
  const int32_t w = sui_width(), h = sui_height();
  const mtg_player_t* pl = &g_game.players[p];
  const int sel = p == g_game.selected, out = mtg_is_out(&g_game, p);
  char name[8];
  player_name(name, sizeof name, p);

  /* layout, identical in both passes */
  /* commander damage: a small map of the table in the lower right corner,
   * shown once there is any (or while one of its cells is selected) */
  const int show_map = 1;
  /* a player cell is CELL px (bigger when this player sees the table upright,
   * i.e. deeper than wide), shrunk if the tile is too small */
  const int32_t cell = vh > vw ? 46 : 38;
  rect_t map = {0, 0, vw * cell / 10, vh * cell / 10};
  if (map.w > w * 40 / 100) map.h = map.h * (w * 40 / 100) / map.w, map.w = w * 40 / 100;
  if (map.h > h * 60 / 100) map.w = map.w * (h * 60 / 100) / map.h, map.h = h * 60 / 100;
  map.x = w - TILE_PAD - map.w, map.y = h - TILE_PAD - map.h;
  const int32_t name_w = g_api->text_width(STICKY_FONT_LARGE, name, STICKY_TEXT_BOLD);
  badge_t b[MTG_NUM_COUNTERS + MTG_NUM_MARKERS];
  const int n = collect_badges(p, b);
  const int32_t bot_w = (show_map ? map.x - BADGE_GAP : w - TILE_PAD) - TILE_PAD;
  const int bot_rows = flow(b, n, TILE_PAD, bot_w, h - TILE_PAD - BADGE_H, -1);
  const int32_t num_top = TILE_PAD + BADGE_H + BADGE_GAP;
  const int32_t num_bot = h - TILE_PAD - bot_rows * (BADGE_H + BADGE_GAP);
  /* life number: left of the map where they would overlap */
  const int32_t num_right = show_map && map.y < num_bot ? map.x - BADGE_GAP : w - TILE_PAD;

  if (sui_drawing()) {
    sui_rect(0, 0, w, h, sel ? 6 : 2, 1);
    sui_text(STICKY_FONT_LARGE, TILE_PAD, TILE_PAD + (BADGE_H - g_api->line_height(STICKY_FONT_LARGE)) / 2, name,
             STICKY_TEXT_BOLD);
    for (int i = 0; i < n; i++) {
      const int bs = badge_selected(p, &b[i]);
      if (bs) sui_fill(b[i].x, b[i].y, b[i].w, BADGE_H, 1);
      else sui_rect(b[i].x, b[i].y, b[i].w, BADGE_H, 2, 1);
      sui_bitmap(b[i].x + 8, b[i].y + (BADGE_H - ICON_SIZE) / 2, b[i].icon, ICON_SIZE, ICON_SIZE, 1, !bs);
      sui_text(BADGE_FONT, b[i].x + 8 + ICON_SIZE + 6, b[i].y + (BADGE_H - g_api->line_height(BADGE_FONT)) / 2,
               b[i].label, STICKY_TEXT_BOLD | (bs ? STICKY_TEXT_WHITE : 0u));
    }
    /* life, as large as the space allows */
    int32_t dh = num_bot - num_top - 8;
    if (dh > 150) dh = 150;
    const int32_t room = num_right - TILE_PAD, max_w = room * 3 / 5 < w * 3 / 5 ? room * 3 / 5 : w * 3 / 5;
    while (dh > 16 && sui_number_width(dh, pl->life) > max_w) dh -= 4;
    if (dh >= 16) {
      const int32_t nw = sui_number_width(dh, pl->life);
      sui_number(TILE_PAD + (room - nw) / 2, num_top + (num_bot - num_top - dh) / 2, dh, pl->life, 1);
    }
    for (int s = 0; show_map && s < np; s++) {
      const rect_t c = map_cell(view[s], vw, vh, map, 2);
      const int cs = g_sel_kind == BADGE_CMD && g_sel_player == p && g_sel_idx == s;
      if (cs) sui_fill(c.x, c.y, c.w, c.h, 1);
      else sui_rect(c.x, c.y, c.w, c.h, s == p ? 3 : 1, 1);
      {
        char num[6];
        num[0] = '\0';
        sui_cat_int(num, sizeof num, pl->commander[s]);
        sui_text_centered(STICKY_FONT_NORMAL, c.x + c.w / 2, c.y + (c.h - g_api->line_height(STICKY_FONT_NORMAL)) / 2,
                          num, STICKY_TEXT_BOLD | (cs ? STICKY_TEXT_WHITE : 0u));
      }
    }
    if (p == g_start_player) { /* inverted label in the top right corner */
      const int32_t lw = g_api->text_width(BADGE_FONT, S_STARTS, STICKY_TEXT_BOLD) + 16;
      sui_fill(w - TILE_PAD - lw, TILE_PAD, lw, BADGE_H, 1);
      sui_text(BADGE_FONT, w - TILE_PAD - lw + 8, TILE_PAD + (BADGE_H - g_api->line_height(BADGE_FONT)) / 2, S_STARTS,
               STICKY_TEXT_BOLD | STICKY_TEXT_WHITE);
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
      sui_text(STICKY_FONT_LARGE, num_right - 10 - g_api->text_width(STICKY_FONT_LARGE, "+", STICKY_TEXT_BOLD), my,
               "+", STICKY_TEXT_BOLD);
    }
    return;
  }

  /* input pass */
  if (sui_long_in(0, 0, w, h)) {
    mtg_select(&g_game, p);
    clear_badge();
    open_detail(p);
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
  if (sui_tap_in(0, 0, TILE_PAD + name_w + 10, TILE_PAD + BADGE_H + 10)) { /* the name */
    mtg_select(&g_game, p);
    clear_badge();
    open_detail(p);
    return;
  }
  for (int s = 0; show_map && s < np; s++) {
    const rect_t c = map_cell(view[s], vw, vh, map, 0);
    if (!sui_tap_in(c.x, c.y, c.w, c.h)) continue;
    if (g_sel_kind == BADGE_CMD && g_sel_player == p && g_sel_idx == s) {
      clear_badge();
    } else {
      g_sel_kind = BADGE_CMD, g_sel_idx = s, g_sel_player = p;
      mtg_select(&g_game, p);
    }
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

/* One row: label, value, and -/+ buttons (+-big too, if big). Returns the delta
 * tapped; a tap elsewhere on the row sets *picked. A selected row is framed. */
static int stepper(int32_t x, int32_t y, int32_t w, int32_t h, const uint32_t* icon, const char* label, int value,
                   int big, int selected, int* picked) {
  if (selected) sui_rect(x - 8, y - 3, w + 16, h + 6, 3, 1);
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
  if (icon) {
    sui_bitmap(x, y + (h - ICON_SIZE) / 2, icon, ICON_SIZE, ICON_SIZE, 1, 1);
    x += ICON_SIZE + 8;
  }
  const int32_t font =
      g_api->text_width(STICKY_FONT_LARGE, label, 0) <= bx - x - 8 ? STICKY_FONT_LARGE : STICKY_FONT_NORMAL;
  sui_text(font, x, y + (h - g_api->line_height(font)) / 2, label, 0);
  if (!delta && sui_tap_in(x - 8, y, w + 16, h)) *picked = 1; /* buttons were checked first */
  return delta;
}

/* One cell of the commander damage map: damage to p from s's commander.
 * No label: the cell sits where s sits. */
static void cmd_cell(int p, int s, rect_t r) {
  const int selected = g_dsel_kind == DSEL_CMD && g_dsel_idx == s;
  sui_rect(r.x, r.y, r.w, r.h, s == p ? 5 : 2, 1); /* own seat: bold */
  const int32_t ax = r.x + 6, ay = r.y + 6, aw = r.w - 12, ah = r.h - 12;
  char num[8];
  num[0] = '\0';
  sui_cat_int(num, sizeof num, g_game.players[p].commander[s]);
  const int32_t lh = g_api->line_height(STICKY_FONT_LARGE);
  int d = 0;
  if (aw >= ah) { /* - value + in a row */
    const int32_t bw = ah < aw / 3 ? ah : aw / 3;
    if (sui_button(ax, ay, bw, ah, "-", 0)) d = -1;
    if (sui_button(ax + aw - bw, ay, bw, ah, "+", 0)) d = 1;
  } else { /* + over value over - */
    const int32_t bh = aw < ah / 3 ? aw : ah / 3;
    if (sui_button(ax, ay, aw, bh, "+", 0)) d = 1;
    if (sui_button(ax, ay + ah - bh, aw, bh, "-", 0)) d = -1;
  }
  /* the value; selected: inverted */
  const int32_t vw = g_api->text_width(STICKY_FONT_LARGE, num, STICKY_TEXT_BOLD) + 16;
  if (selected) sui_fill(ax + (aw - vw) / 2, ay + (ah - lh) / 2 - 4, vw, lh + 8, 1);
  sui_text_centered(STICKY_FONT_LARGE, ax + aw / 2, ay + (ah - lh) / 2, num,
                    STICKY_TEXT_BOLD | (selected ? STICKY_TEXT_WHITE : 0u));
  if (d) {
    mtg_add_commander(&g_game, p, s, d), changed();
  } else if (sui_tap_in(r.x, r.y, r.w, r.h)) {
    g_dsel_kind = DSEL_CMD, g_dsel_idx = s;
    g_api->request_redraw(STICKY_REDRAW_FAST);
  }
}

static void detail(void) {
  const int p = g_detail_player, n = g_game.num_players;
  /* the seats as p sees them; also selects p's full-screen frame */
  rect_t view[MTG_MAX_PLAYERS];
  int32_t w, h;
  int32_t gw, gh;
  schematic(p, view, &gw, &gh); /* also selects p's full-screen frame */
  w = sui_width(), h = sui_height();
  char buf[32];
  player_name(buf, sizeof buf, p);
  sui_text(STICKY_FONT_LARGE, 20, 14, buf, STICKY_TEXT_BOLD);
  if (has_keyboard()) { /* tap the name to type a new one */
    const int32_t nw = g_api->text_width(STICKY_FONT_LARGE, buf, STICKY_TEXT_BOLD);
    sui_fill(20, 14 + g_api->line_height(STICKY_FONT_LARGE) + 2, nw, 2, 1);
    if (sui_tap_in(0, 0, 20 + nw + 30, 56)) rename_player(p, seat_rot(p));
  }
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
  int picked = 0;
  int d = stepper(x, y, col_w, rh, 0, S_LIFE, g_game.players[p].life, 5, g_dsel_kind == DSEL_LIFE, &picked);
  if (d) mtg_add_life(&g_game, p, d), changed();
  if (picked) g_dsel_kind = DSEL_LIFE, g_api->request_redraw(STICKY_REDRAW_FAST);
  for (int c = 0; c < MTG_NUM_COUNTERS; c++) {
    y += rh + ROW_GAP;
    picked = 0;
    d = stepper(x, y, col_w, rh, kCounterIcons[c], kCounterNames[c], mtg_counter(&g_game, p, (mtg_counter_t)c), 0,
                g_dsel_kind == DSEL_COUNTER && g_dsel_idx == c, &picked);
    if (d) mtg_add_counter(&g_game, p, (mtg_counter_t)c, d), changed();
    if (picked) g_dsel_kind = DSEL_COUNTER, g_dsel_idx = c, g_api->request_redraw(STICKY_REDRAW_FAST);
  }
  if (two_cols) x = 40 + col_w, y = top;
  else y += rh + ROW_GAP + 4;

  const int32_t lh = g_api->line_height(STICKY_FONT_NORMAL);
  sui_text(STICKY_FONT_NORMAL, x, y, S_CMD_DAMAGE, STICKY_TEXT_BOLD);
  const int32_t my = y + lh + 4, mh = h - 10 - rh - ROW_GAP - my;
  const rect_t map = {x, my, col_w, mh};
  for (int s = 0; s < n; s++) cmd_cell(p, s, map_cell(view[s], gw, gh, map, 3));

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
  /* seating: only 4 players have a choice; applies right away, also to a running game */
  if (g_menu_players == 4) {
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
    y += bh + gap;
  }
  y += gap;
  if (sui_button(20, y, w - 40, h - y - 20 < 90 ? h - y - 20 : 90, S_NEW_GAME, SUI_BOLD)) {
    mtg_new_game(&g_game, g_menu_players, g_menu_life);
    /* the moment of the tap is random enough for a start player */
    g_start_player = (int)((g_api->millis() ^ (g_api->time_now() * 2654435761u)) % (uint32_t)g_game.num_players);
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

/* One step up/down from the side buttons, a swipe or a circle. Where on the
 * screen a gesture happens does not matter. */
static void step(int d) {
  if (g_screen == SCREEN_DETAIL) {
    const int p = g_detail_player;
    if (g_dsel_kind == DSEL_COUNTER) mtg_add_counter(&g_game, p, (mtg_counter_t)g_dsel_idx, d);
    else if (g_dsel_kind == DSEL_CMD) mtg_add_commander(&g_game, p, g_dsel_idx, d);
    else mtg_add_life(&g_game, p, d);
    changed();
  } else if (g_screen == SCREEN_BOARD) {
    if (g_sel_kind != BADGE_NONE) {
      step_badge(d);
    } else {
      mtg_add_life_selected(&g_game, d);
      changed();
    }
  }
}

/* Up/down of a swipe as seen by the player it acts on (the selected one, or
 * the one whose details are open). 0 for sideways swipes. */
static int swipe_step(const sticky_event_t* ev) {
  sui_begin(g_api, ev);
  if (g_screen == SCREEN_DETAIL) {
    const int rot = table_frame();
    sui_frame(0, 0, g_api->screen_width(), g_api->screen_height(), (seat(g_detail_player)->rot + rot) & 3);
  } else {
    seat_frame(g_sel_kind != BADGE_NONE ? g_sel_player : g_game.selected);
  }
  const int dir = sui_swipe_dir();
  return dir == STICKY_SWIPE_UP ? 1 : dir == STICKY_SWIPE_DOWN ? -1 : 0;
}

static void mtg_event(const sticky_event_t* ev) {
  /* any input ends the start player mark (the input itself still counts) */
  if (g_start_player >= 0 && ev->type != STICKY_EV_TEXT) {
    g_start_player = -1;
    g_api->request_redraw(STICKY_REDRAW_FAST);
  }
  if (ev->type == STICKY_EV_BUTTON) {
    if (ev->code == STICKY_BTN_ACTION) {
      clear_badge();
      go(g_screen == SCREEN_BOARD ? SCREEN_MENU : SCREEN_BOARD);
      return;
    }
    step(ev->code == STICKY_BTN_UP ? 1 : -1);
    return;
  }
  if (ev->type == STICKY_EV_TEXT) { /* the keyboard closed */
    if (ev->code == 1 && g_rename_player >= 0) {
      char name[NAME_MAX + 1];
      g_api->text_result(name, sizeof name);
      g_names[g_rename_player][0] = '\0';
      sui_cat(g_names[g_rename_player], NAME_MAX + 1, name);
      g_api->kv_set("names", g_names, sizeof g_names);
    }
    g_rename_player = -1;
    go(g_screen);
    return;
  }
  /* gestures with two fingers step by 10 */
  const int amount = ev->fingers >= 2 ? 10 : 1;
  if (ev->type == STICKY_EV_ROTATE) {
    step(ev->code == STICKY_ROTATE_CW ? amount : -amount);
    return;
  }
  if (ev->type == STICKY_EV_SWIPE) {
    const int d = swipe_step(ev);
    if (d) step(d * amount);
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
    .icon = kIcon,
};

STICKY_APP_ENTRY {
  g_api = api;
  /* everything up to lang is required; the keyboard is optional (has_keyboard) */
  if (api->version < 1 || api->size < offsetof(sticky_api_t, lang) + sizeof(api->lang)) return 0;
  return &g_app;
}
