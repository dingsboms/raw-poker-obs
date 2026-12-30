#include "feed.h"

#include <cJSON.h>
#include <stdio.h>
#include <string.h>

const char *const feed_subscribe =
    "{\"Subscribe\":{\"request_id\":1,\"query_strings\":["
    "\"SELECT * FROM broadcast_game_pb\","
    "\"SELECT * FROM broadcast_seats_pb\","
    "\"SELECT * FROM broadcast_equities\"]}}";

static int hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// "0801" becomes the bytes 8 and 1. Returns how many, or 0 if it isn't hex or
// doesn't fit.
static size_t from_hex(const char *hex, uint8_t *bytes, size_t max) {
  size_t length = strlen(hex);
  if (length % 2 != 0 || length / 2 > max) return 0;
  for (size_t i = 0; i < length / 2; i++) {
    int high = hex_digit(hex[i * 2]);
    int low = hex_digit(hex[i * 2 + 1]);
    if (high < 0 || low < 0) return 0;
    bytes[i] = (uint8_t)(high * 16 + low);
  }
  return length / 2;
}

static struct feed_seat *find_seat(struct feed *feed, const char *id) {
  for (int i = 0; i < FEED_SEATS_MAX; i++) {
    struct feed_seat *seat = &feed->seats[i];
    if (seat->size > 0 && strcmp(seat->id, id) == 0) return seat;
  }
  return NULL;
}

static struct feed_seat *free_seat(struct feed *feed) {
  for (int i = 0; i < FEED_SEATS_MAX; i++) {
    if (feed->seats[i].size == 0) return &feed->seats[i];
  }
  return NULL;
}

// The columns are: id, game, player, win chance, key.
static bool apply_chance(struct feed *feed, bool is_insert, const cJSON *row) {
  const char *id = cJSON_GetStringValue(cJSON_GetArrayItem(row, 0));
  const char *uid = cJSON_GetStringValue(cJSON_GetArrayItem(row, 2));
  const cJSON *number = cJSON_GetArrayItem(row, 3);
  if (id == NULL || uid == NULL || !cJSON_IsNumber(number)) return false;

  struct feed_chance *place = NULL;
  for (int i = 0; i < FEED_SEATS_MAX; i++) {
    struct feed_chance *chance = &feed->chances[i];
    bool is_free = chance->player_uid[0] == '\0';
    if (!is_free && strcmp(chance->id, id) == 0) {
      place = chance; // the one we already have
      break;
    }
    if (is_free && place == NULL) place = chance;
  }
  if (!is_insert) {
    if (place != NULL) place->player_uid[0] = '\0';
    return true;
  }
  if (place == NULL || strlen(id) >= sizeof place->id || uid[0] == '\0' ||
      strlen(uid) >= sizeof place->player_uid) {
    return false;
  }
  double chance = number->valuedouble;
  if (!(chance >= 0 && chance <= 1)) return false;
  snprintf(place->id, sizeof place->id, "%s", id);
  snprintf(place->player_uid, sizeof place->player_uid, "%s", uid);
  place->chance = (float)chance;
  return true;
}

enum table_kind { GAME_TABLE, SEATS_TABLE, CHANCES_TABLE };

// A row is its columns in order. We need the first (id) and the last (bytes).
static bool apply_row(struct feed *feed, enum table_kind kind, bool is_insert,
                      const cJSON *row) {
  if (kind == CHANCES_TABLE) return apply_chance(feed, is_insert, row);

  int columns = kind == GAME_TABLE ? 2 : 4;
  if (cJSON_GetArraySize(row) != columns) return false;
  const char *id = cJSON_GetStringValue(cJSON_GetArrayItem(row, 0));
  const char *hex = cJSON_GetStringValue(cJSON_GetArrayItem(row, columns - 1));
  if (id == NULL || hex == NULL) return false;

  if (kind == GAME_TABLE) {
    feed->view_size =
        is_insert ? from_hex(hex, feed->view, sizeof feed->view) : 0;
    return !is_insert || feed->view_size > 0;
  }

  struct feed_seat *seat = find_seat(feed, id);
  if (!is_insert) {
    if (seat != NULL) seat->size = 0;
    return true;
  }
  if (seat == NULL) seat = free_seat(feed);
  if (seat == NULL || strlen(id) >= sizeof seat->id) return false;
  snprintf(seat->id, sizeof seat->id, "%s", id);
  seat->size = from_hex(hex, seat->bytes, sizeof seat->bytes);
  return seat->size > 0;
}

static bool apply_rows(struct feed *feed, enum table_kind kind, bool is_insert,
                       const cJSON *rows) {
  const cJSON *item;
  cJSON_ArrayForEach(item, rows) {
    // Each row is itself JSON, packed inside a string.
    const char *text = cJSON_GetStringValue(item);
    cJSON *row = text != NULL ? cJSON_Parse(text) : NULL;
    bool ok = apply_row(feed, kind, is_insert, row);
    cJSON_Delete(row);
    if (!ok) return false;
  }
  return true;
}

static enum feed_result apply_tables(struct feed *feed, const cJSON *tables) {
  enum feed_result result = FEED_NOTHING;
  const cJSON *table;
  cJSON_ArrayForEach(table, tables) {
    const char *name =
        cJSON_GetStringValue(cJSON_GetObjectItem(table, "table_name"));
    if (name == NULL) return FEED_BROKEN;
    enum table_kind kind;
    if (strcmp(name, "broadcast_game_pb") == 0) {
      kind = GAME_TABLE;
    } else if (strcmp(name, "broadcast_seats_pb") == 0) {
      kind = SEATS_TABLE;
    } else if (strcmp(name, "broadcast_equities") == 0) {
      kind = CHANCES_TABLE;
    } else {
      continue;
    }

    const cJSON *update;
    cJSON_ArrayForEach(update, cJSON_GetObjectItem(table, "updates")) {
      // A changed row is sent as the old one deleted and the new one inserted,
      // so the order matters.
      if (!apply_rows(feed, kind, false,
                      cJSON_GetObjectItem(update, "deletes")) ||
          !apply_rows(feed, kind, true,
                      cJSON_GetObjectItem(update, "inserts"))) {
        return FEED_BROKEN;
      }
      result = FEED_CHANGED;
    }
  }
  return result;
}

void feed_reset(struct feed *feed) {
  memset(feed, 0, sizeof *feed);
}

enum feed_result feed_message(struct feed *feed, const char *message) {
  cJSON *json = cJSON_Parse(message);
  if (json == NULL) return FEED_BROKEN;

  // Asking for something inside NULL just gives NULL again, so these chains are
  // safe even when a part is missing.
  const cJSON *first = cJSON_GetObjectItem(json, "InitialSubscription");
  const cJSON *change = cJSON_GetObjectItem(json, "TransactionUpdate");
  enum feed_result result = FEED_NOTHING;

  if (cJSON_HasObjectItem(json, "SubscriptionError")) {
    result = FEED_REFUSED;
  } else if (first != NULL) {
    feed_reset(feed); // this message has everything
    result = apply_tables(
        feed, cJSON_GetObjectItem(cJSON_GetObjectItem(first, "database_update"),
                                  "tables"));
    if (result == FEED_NOTHING) result = FEED_CHANGED; // no game right now
  } else if (change != NULL) {
    const cJSON *status = cJSON_GetObjectItem(change, "status");
    result = apply_tables(
        feed, cJSON_GetObjectItem(cJSON_GetObjectItem(status, "Committed"),
                                  "tables"));
  }

  cJSON_Delete(json);
  return result;
}

enum decode_result feed_game(const struct feed *feed, struct game *game) {
  enum decode_result result = decode_game(feed->view, feed->view_size, game);
  for (int i = 0; i < FEED_SEATS_MAX && result == DECODE_OK; i++) {
    const struct feed_seat *seat = &feed->seats[i];
    if (seat->size > 0) result = decode_hand(seat->bytes, seat->size, game);
  }
  if (result != DECODE_OK) return result;

  for (int i = 0; i < game->player_count; i++) {
    struct player *player = &game->players[i];
    for (int c = 0; c < FEED_SEATS_MAX; c++) {
      if (strcmp(player->uid, feed->chances[c].player_uid) != 0) continue;
      player->has_win_chance = true;
      player->win_chance = feed->chances[c].chance;
    }
  }
  return result;
}
