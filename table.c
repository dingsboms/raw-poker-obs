#include "table.h"

#include <stdio.h>
#include <util/threading.h>

#include "arrange.h"
#include "board.h"
#include "icon.h"
#include "live.h"
#include "naming.h"
#include "pot.h"
#include "seat.h"
#include "seating.h"
#include "text.h"

#define GAP 20
#define SEATS_PER_ROW 4
#define SEAT_ROWS (PLAYERS_MAX / SEATS_PER_ROW)
#define TABLE_WIDTH (SEATS_PER_ROW * SEAT_WIDTH + (SEATS_PER_ROW - 1) * GAP)
#define BOARD_X ((TABLE_WIDTH - BOARD_WIDTH) / 2)
#define POT_X ((TABLE_WIDTH - POT_WIDTH) / 2)
#define POT_Y (BOARD_HEIGHT + GAP)
#define SEATS_Y (POT_Y + POT_HEIGHT + GAP)
#define WHITE 0xFFFFFFFF

// Which pieces, as bits in one number: bit 0 is the pot, and the rest are the
// players. With bits, "in the game but not placed yet" is just
// `in_game & ~placed`.
#define PIECE_COUNT (1 + PLAYERS_MAX)
#define POT_BIT (1L << 0)
#define PLAYER_BIT(index) (1L << (1 + (index)))

// The source that streamers add. First it shows the whole table. When the game
// appears, it puts the pot and the players in the scene as sources of their own,
// and only shows the community cards from then on.
struct table {
  obs_source_t *source; // ourselves, as OBS sees us
  struct live *live;    // our game
  struct live_seen seen;
  enum connection_status status;
  struct game game;

  struct board board;
  struct seat seats[PLAYERS_MAX];
  struct pot pot;
  obs_source_t *message; // like "Connecting..."

  float wait; // seconds until we may try to arrange again

  // Two threads use these, so only touch them with os_atomic functions.
  volatile bool is_accepted;  // has the streamer clicked OK?
  volatile long placed;       // the pieces we have put in the scene
  volatile bool is_arranging; // is arrange_now on its way?
};

// Are the pot and the players sources of their own now?
static bool is_split(struct table *table) {
  return os_atomic_load_long(&table->placed) != 0;
}

static float seat_x(int index) {
  int column = index % SEATS_PER_ROW; // % is the remainder: 5 % 4 is 1
  return (float)(column * (SEAT_WIDTH + GAP));
}

static float seat_y(int index) {
  int row = index / SEATS_PER_ROW; // whole numbers round down: 5 / 4 is 1
  return (float)(SEATS_Y + row * (SEAT_HEIGHT + GAP));
}

static const char *table_name(void *type_data) {
  UNUSED_PARAMETER(type_data);
  return "Raw Poker";
}

struct arrange_task {
  obs_source_t *source;
  long wanted;
  char names[PLAYERS_MAX][256]; // a copy, because the game may change meanwhile
};

// Runs on the same thread as OBS's windows, where it's safe to change scenes.
static void arrange_now(void *data) {
  struct arrange_task *task = data;
  struct table *table = obs_obj_get_data(task->source);

  // Once we only show the community cards, our corner is theirs.
  long placed = os_atomic_load_long(&table->placed);
  float left = placed == 0 ? 0 : BOARD_X;

  struct place places[PIECE_COUNT] = {
      {"raw_poker_pot", "Pot", 0, POT_X - left, POT_Y, false},
  };
  for (int i = 0; i < PLAYERS_MAX; i++) {
    places[1 + i] = (struct place){"raw_poker_seat", task->names[i], i + 1,
                                   seat_x(i) - left, seat_y(i),      false};
  }
  for (int i = 0; i < PIECE_COUNT; i++) {
    places[i].is_wanted = (task->wanted & (1L << i)) != 0;
  }

  if (arrange_pieces(task->source, live_id(table->live), places, PIECE_COUNT,
                     placed == 0, BOARD_X, 0)) {
    os_atomic_set_long(&table->placed, placed | task->wanted);
    if (placed == 0) naming_replace_default(task->source, "Community Cards");
  }
  os_atomic_set_bool(&table->is_arranging, false);
  obs_source_release(task->source);
  bfree(task);
}

// Adds pieces that are missing, like a player who just joined. We remember what
// we've added, so a piece that the streamer deletes stays deleted.
static void arrange_if_needed(struct table *table, float seconds) {
  table->wait -= seconds;
  if (table->status != CONNECTION_LIVE || table->wait > 0) return;
  if (!os_atomic_load_bool(&table->is_accepted)) return;
  if (os_atomic_load_bool(&table->is_arranging)) return;

  long in_game = POT_BIT;
  for (int i = 0; i < PLAYERS_MAX; i++) {
    if (seating_is_taken(&table->game, i)) in_game |= PLAYER_BIT(i);
  }
  long wanted = in_game & ~os_atomic_load_long(&table->placed);
  if (wanted == 0) return;

  // Holding on to the source means it can't disappear before the task runs.
  obs_source_t *source = obs_source_get_ref(table->source);
  if (source == NULL) return;
  struct arrange_task *task = bzalloc(sizeof(struct arrange_task));
  task->source = source;
  task->wanted = wanted;
  for (int i = 0; i < table->game.player_count; i++) {
    const char *name = table->game.players[i].name;
    if (name[0] != '\0') {
      snprintf(task->names[i], sizeof task->names[i], "%s", name);
    } else {
      snprintf(task->names[i], sizeof task->names[i], "Player %d", i + 1);
    }
  }
  table->wait = 1; // if it doesn't work, don't try again on every frame
  os_atomic_set_bool(&table->is_arranging, true);
  obs_queue_task(OBS_TASK_UI, arrange_now, task, false);
}

static obs_properties_t *table_properties(void *data) {
  struct table *table = data;
  obs_properties_t *props = obs_properties_create();
  // Don't change anything until they click OK.
  obs_properties_set_flags(props, OBS_PROPERTIES_DEFER_UPDATE);
  live_add_link(table != NULL ? table->live : NULL, props,
                table != NULL ? table->source : NULL);
  return props;
}

// OBS calls this when they click OK, but not when the source is created.
static void table_update(void *data, obs_data_t *settings) {
  struct table *table = data;
  live_update(table->live, settings);
  os_atomic_set_bool(&table->is_accepted, true);
}

static void table_save(void *data, obs_data_t *settings) {
  struct table *table = data;
  obs_data_set_bool(settings, "accepted",
                    os_atomic_load_bool(&table->is_accepted));
  obs_data_set_int(settings, "placed", os_atomic_load_long(&table->placed));
  live_save(table->live, settings);
}

static void *table_create(obs_data_t *settings, obs_source_t *source) {
  struct table *table = bzalloc(sizeof(struct table));
  table->source = source;
  table->status = CONNECTION_CONNECTING;
  // First, because it empties the settings of a copy.
  table->live = live_join_table(settings, source);
  live_update(table->live, settings);
  board_create(&table->board);
  for (int i = 0; i < PLAYERS_MAX; i++) {
    seat_create(&table->seats[i]);
  }
  pot_create(&table->pot);
  table->message = text_create(100);
  table->placed = (long)obs_data_get_int(settings, "placed");
  // Version 0.1.0 didn't save "accepted", but it did save what it placed.
  table->is_accepted =
      obs_data_get_bool(settings, "accepted") || table->placed != 0;
  return table;
}

static void table_destroy(void *data) {
  struct table *table = data;
  live_leave(table->live, table->source);
  board_destroy(&table->board);
  for (int i = 0; i < PLAYERS_MAX; i++) {
    seat_destroy(&table->seats[i]);
  }
  pot_destroy(&table->pot);
  obs_source_release(table->message);
  bfree(table);
}

static uint32_t table_width(void *data) {
  return is_split(data) ? BOARD_WIDTH : TABLE_WIDTH;
}

static uint32_t table_height(void *data) {
  if (is_split(data)) return BOARD_HEIGHT;
  return SEATS_Y + SEAT_ROWS * SEAT_HEIGHT + (SEAT_ROWS - 1) * GAP;
}

// Called for every frame, before drawing. Picks up news about the game.
static void table_tick(void *data, float seconds) {
  struct table *table = data;
  bool is_new = live_poll(table->live, &table->seen, &table->status, &table->game);
  arrange_if_needed(table, seconds);
  pot_tick(&table->pot, seconds);
  for (int i = 0; i < PLAYERS_MAX; i++) {
    seat_tick(&table->seats[i], seconds);
  }
  if (!is_new) return;

  // `const` and `*`: look at the game where it is, without copying or changing it.
  const struct game *game = &table->game;
  board_show(&table->board, game);
  for (int i = 0; i < game->player_count; i++) {
    seat_show(&table->seats[i], &game->players[i], game);
  }

  if (table->status == CONNECTION_LIVE) {
    pot_show(&table->pot, game);
  } else {
    text_set(table->message, live_message(table->status), WHITE);
  }
}

static void table_render(void *data, gs_effect_t *unused) {
  UNUSED_PARAMETER(unused);
  struct table *table = data;
  if (is_split(table)) {
    if (table->status == CONNECTION_LIVE) {
      board_draw(&table->board, 0, 0);
    } else {
      text_draw(table->message, 0, 120, BOARD_WIDTH, 110, ALIGN_CENTER);
    }
    return;
  }

  board_draw(&table->board, BOARD_X, 0);
  if (table->status == CONNECTION_LIVE) {
    pot_draw(&table->pot, POT_X, POT_Y);
  } else {
    text_draw(table->message, 0, POT_Y, TABLE_WIDTH, POT_HEIGHT, ALIGN_CENTER);
  }
  for (int i = 0; i < table->game.player_count; i++) {
    if (!seating_is_taken(&table->game, i)) continue;
    seat_draw(&table->seats[i], seat_x(i), seat_y(i));
  }
}

struct obs_source_info table_info = {
    .id = "raw_poker_table",
    .type = OBS_SOURCE_TYPE_INPUT,
    .output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW,
    .get_name = table_name,
    .create = table_create,
    .destroy = table_destroy,
    .get_properties = table_properties,
    .update = table_update,
    .save = table_save,
    .get_width = table_width,
    .get_height = table_height,
    .video_tick = table_tick,
    .video_render = table_render,
    .icon_type = OBS_ICON_TYPE_CUSTOM,
    .get_dark_icon = icon_dark,
    .get_light_icon = icon_light,
};
