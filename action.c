#include "action.h"

#include <string.h>

static const struct player *find_player(const struct game *game,
                                        const char *uid) {
  for (int i = 0; i < game->player_count; i++) {
    if (strcmp(game->players[i].uid, uid) == 0) return &game->players[i];
  }
  return NULL;
}

static uint32_t highest_bet(const struct game *game) {
  uint32_t highest = 0;
  for (int i = 0; i < game->player_count; i++) {
    if (game->players[i].bet > highest) highest = game->players[i].bet;
  }
  return highest;
}

static void act(struct player *player, enum action action, uint32_t amount) {
  player->action = action;
  player->action_amount = amount;
  player->action_number++;
  player->is_action_current = true;
}

// `to_match` is the highest bet before this player did anything.
static void find_one(const struct player *before, struct player *now,
                     uint32_t to_match, bool is_new_street) {
  uint32_t bet_before = is_new_street ? 0 : before->bet;
  uint32_t left = now->chips - now->prize; // what they had before winning
  uint32_t paid = before->chips > left ? before->chips - left : 0;

  if (now->folded && !before->folded) {
    act(now, ACTION_FOLD, 0);
  } else if (paid > 0 && left == 0) {
    act(now, ACTION_ALL_IN, before->bet + paid);
  } else if (paid > 0 && now->bet > to_match) {
    act(now, to_match > 0 ? ACTION_RAISE : ACTION_BET, now->bet);
  } else if (paid > 0) {
    act(now, ACTION_CALL, paid);
  } else if (before->is_turn && (!now->is_turn || is_new_street) &&
             now->bet == bet_before) {
    act(now, ACTION_CHECK, 0);
  }
}

void action_find(const struct game *before, struct game *now) {
  if (before->player_count == 0 || !now->in_hand) return;

  bool is_new_hand = !before->in_hand || (before->is_over && !now->is_over) ||
                     now->street < before->street;
  bool is_new_street = now->street != before->street;
  uint32_t to_match = is_new_street ? 0 : highest_bet(before);

  for (int i = 0; i < now->player_count; i++) {
    struct player *player = &now->players[i];
    const struct player *old = find_player(before, player->uid);
    if (old == NULL) continue;

    // Remember the last action until there's a new one.
    player->action_number = old->action_number;
    if (is_new_hand) {
      // The only bets at the start of a hand are the blinds.
      if (player->bet > 0) act(player, ACTION_BLIND, player->bet);
      continue;
    }
    player->action = old->action;
    player->action_amount = old->action_amount;
    player->is_action_current = old->is_action_current && !is_new_street;
    if (!before->is_over) find_one(old, player, to_match, is_new_street);
  }
}
