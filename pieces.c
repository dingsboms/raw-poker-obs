#include "pieces.h"

#include <stdio.h>
#include <string.h>

#include "icon.h"
#include "live.h"
#include "naming.h"
#include "pot.h"
#include "seat.h"
#include "seating.h"

enum kind { POT, SEAT };

struct piece {
  obs_source_t *source; // ourselves, as OBS sees us
  enum kind kind;
  struct live *live; // the game it belongs to
  struct live_seen seen;
  enum connection_status status;
  struct game game;

  struct pot pot;   // only for POT
  struct seat seat; // only for SEAT
  int seat_index;   // only for SEAT: 0 is the first place
  char uid[128];    // only for SEAT: who we have saved in the settings
  char name[256];   // only for SEAT: and their name
};

static const char *pot_name(void *type_data) {
  UNUSED_PARAMETER(type_data);
  return "Raw Poker Pot";
}

static const char *seat_name(void *type_data) {
  UNUSED_PARAMETER(type_data);
  return "Raw Poker Player";
}

static bool has_player(const struct piece *piece) {
  return piece->status == CONNECTION_LIVE &&
         seating_is_taken(&piece->game, piece->seat_index);
}

struct player_task {
  obs_source_t *source;
  char uid[128];
  char name[256];
};

// Runs on the same thread as OBS's windows, where it's safe to change names.
static void save_player_now(void *data) {
  struct player_task *task = data;
  obs_data_t *settings = obs_source_get_settings(task->source);
  obs_data_set_string(settings, "player_uid", task->uid);
  obs_data_release(settings);
  if (task->name[0] != '\0') naming_follow(task->source, task->name);
  obs_source_release(task->source);
  bfree(task);
}

// Remembers who sits here, for after a restart, and names the source after them.
static void save_player_if_needed(struct piece *piece) {
  if (!has_player(piece)) return;
  const struct player *player = &piece->game.players[piece->seat_index];
  if (strcmp(piece->uid, player->uid) == 0 &&
      strcmp(piece->name, player->name) == 0) {
    return;
  }
  obs_source_t *source = obs_source_get_ref(piece->source);
  if (source == NULL) return; // we're being removed
  snprintf(piece->uid, sizeof piece->uid, "%s", player->uid);
  snprintf(piece->name, sizeof piece->name, "%s", player->name);
  struct player_task *task = bzalloc(sizeof(struct player_task));
  task->source = source;
  snprintf(task->uid, sizeof task->uid, "%s", player->uid);
  snprintf(task->name, sizeof task->name, "%s", player->name);
  obs_queue_task(OBS_TASK_UI, save_player_now, task, false);
}

// Makes what we draw match the game.
static void piece_show(struct piece *piece) {
  bool is_live = piece->status == CONNECTION_LIVE;
  switch (piece->kind) {
  case POT:
    if (is_live) pot_show(&piece->pot, &piece->game);
    break;
  case SEAT:
    if (has_player(piece)) {
      seat_show(&piece->seat, &piece->game.players[piece->seat_index],
                &piece->game);
    }
    break;
  }
}

static void piece_defaults(obs_data_t *settings) {
  obs_data_set_default_int(settings, "seat", 1);
  obs_data_set_default_string(settings, LIVE_ID, LIVE_FIRST_ID);
}

static void piece_update(void *data, obs_data_t *settings) {
  struct piece *piece = data;
  int seat = (int)obs_data_get_int(settings, "seat");
  if (seat < 1) seat = 1;
  if (seat > PLAYERS_MAX) seat = PLAYERS_MAX;
  piece->seat_index = seat - 1;
  piece_show(piece);
}

static void *piece_create(enum kind kind, obs_data_t *settings,
                          obs_source_t *source) {
  struct piece *piece = bzalloc(sizeof(struct piece));
  piece->source = source;
  piece->kind = kind;
  piece->status = CONNECTION_CONNECTING;
  if (kind == POT) pot_create(&piece->pot);
  if (kind == SEAT) seat_create(&piece->seat);
  piece->live = live_join(obs_data_get_string(settings, LIVE_ID));
  piece_update(piece, settings);
  if (kind == SEAT) {
    live_restore_place(piece->live, piece->seat_index,
                       obs_data_get_string(settings, "player_uid"));
  }
  return piece;
}

static void *pot_piece_create(obs_data_t *settings, obs_source_t *source) {
  return piece_create(POT, settings, source);
}

static void *seat_piece_create(obs_data_t *settings, obs_source_t *source) {
  return piece_create(SEAT, settings, source);
}

static void piece_destroy(void *data) {
  struct piece *piece = data;
  live_leave(piece->live, piece->source);
  if (piece->kind == POT) pot_destroy(&piece->pot);
  if (piece->kind == SEAT) seat_destroy(&piece->seat);
  bfree(piece);
}

static uint32_t piece_width(void *data) {
  struct piece *piece = data;
  switch (piece->kind) {
  case POT: return POT_WIDTH;
  default: return SEAT_WIDTH;
  }
}

static uint32_t piece_height(void *data) {
  struct piece *piece = data;
  switch (piece->kind) {
  case POT: return POT_HEIGHT;
  default: return SEAT_HEIGHT;
  }
}

static void piece_tick(void *data, float seconds) {
  struct piece *piece = data;
  if (piece->kind == POT) pot_tick(&piece->pot, seconds);
  if (piece->kind == SEAT) seat_tick(&piece->seat, seconds);
  if (live_poll(piece->live, &piece->seen, &piece->status, &piece->game)) {
    piece_show(piece);
    if (piece->kind == SEAT) save_player_if_needed(piece);
  }
}

static void piece_render(void *data, gs_effect_t *unused) {
  UNUSED_PARAMETER(unused);
  struct piece *piece = data;
  bool is_live = piece->status == CONNECTION_LIVE;
  switch (piece->kind) {
  case POT:
    if (is_live) pot_draw(&piece->pot, 0, 0);
    break;
  case SEAT:
    // An empty seat draws nothing, but keeps its size so it can be moved.
    if (has_player(piece)) seat_draw(&piece->seat, 0, 0);
    break;
  }
}

// The two forms only differ in the first lines. A macro is copy and paste
// done by the compiler, so the rest is written once.
//
// CAP_DISABLED keeps them out of the + menu. The Raw Poker window adds them.
#define PIECE_INFO(ID, NAME, CREATE)                                           \
  {                                                                            \
      .id = ID,                                                                \
      .type = OBS_SOURCE_TYPE_INPUT,                                           \
      .output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW |              \
                      OBS_SOURCE_CAP_DISABLED,                                 \
      .get_name = NAME,                                                        \
      .create = CREATE,                                                        \
      .destroy = piece_destroy,                                                \
      .get_defaults = piece_defaults,                                          \
      .update = piece_update,                                                  \
      .get_width = piece_width,                                                \
      .get_height = piece_height,                                              \
      .video_tick = piece_tick,                                                \
      .video_render = piece_render,                                            \
      .icon_type = OBS_ICON_TYPE_CUSTOM,                                       \
      .get_dark_icon = icon_dark,                                              \
      .get_light_icon = icon_light,                                            \
  }

struct obs_source_info pot_piece_info =
    PIECE_INFO("raw_poker_pot", pot_name, pot_piece_create);
struct obs_source_info seat_piece_info =
    PIECE_INFO("raw_poker_seat", seat_name, seat_piece_create);
