#include "seating.h"

#include <stdio.h>
#include <string.h>

static int find_player(const struct game *game, const char *uid) {
  for (int i = 0; i < game->player_count; i++) {
    if (uid[0] != '\0' && strcmp(game->players[i].uid, uid) == 0) return i;
  }
  return -1;
}

static int find_place(const struct seating *seating, const char *uid) {
  for (int i = 0; i < PLAYERS_MAX; i++) {
    if (strcmp(seating->uids[i], uid) == 0) return i;
  }
  return -1;
}

void seating_arrange(struct seating *seating, struct game *game) {
  // First everyone who doesn't have a place yet.
  for (int i = 0; i < game->player_count; i++) {
    const char *uid = game->players[i].uid;
    if (uid[0] == '\0' || find_place(seating, uid) >= 0) continue;
    for (int place = 0; place < PLAYERS_MAX; place++) {
      if (find_player(game, seating->uids[place]) >= 0) continue;
      snprintf(seating->uids[place], sizeof seating->uids[place], "%s", uid);
      seating->last[place] = (struct player){0};
      break;
    }
  }

  struct player players[PLAYERS_MAX] = {0};
  int count = 0;
  for (int place = 0; place < PLAYERS_MAX; place++) {
    int player = find_player(game, seating->uids[place]);
    struct player *last = &seating->last[place];
    if (player >= 0) {
      *last = game->players[player];
      players[place] = *last;
    } else if (last->uid[0] != '\0' && last->chips == 0 &&
               game->player_count > 0) {
      struct player *out = &players[place];
      snprintf(out->uid, sizeof out->uid, "%s", last->uid);
      snprintf(out->name, sizeof out->name, "%s", last->name);
      out->folded = true; // no cards and no turn
      out->is_out = true;
    } else {
      continue;
    }
    count = place + 1;
  }
  memcpy(game->players, players, sizeof players);
  game->player_count = count;
}

void seating_new_game(struct seating *seating) {
  memset(seating->last, 0, sizeof seating->last);
}

bool seating_is_taken(const struct game *game, int place) {
  return place < game->player_count && game->players[place].uid[0] != '\0';
}
