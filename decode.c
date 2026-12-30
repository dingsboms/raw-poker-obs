#include "decode.h"

#include <pb_decode.h>
#include <stdio.h>
#include <string.h>

#include "game.pb.h" // generated from proto/game.proto by `make proto`

#define NEWEST_VERSION 1

// An unknown suit or rank becomes a face-down card, never a wrong one.
static struct playing_card to_card(rawpoker_v1_Card from) {
  struct playing_card card = {0};
  int suit = (int)from.suit;
  int rank = (int)from.rank;
  if (suit >= SUIT_HEARTS && suit <= SUIT_SPADES && rank >= 2 && rank <= 14) {
    card.suit = (enum suit)suit;
    card.rank = rank;
  }
  return card;
}

enum decode_result decode_game(const uint8_t *bytes, size_t size,
                               struct game *game) {
  rawpoker_v1_GameView view = rawpoker_v1_GameView_init_zero;
  pb_istream_t stream = pb_istream_from_buffer(bytes, size);
  if (!pb_decode(&stream, rawpoker_v1_GameView_fields, &view)) {
    return DECODE_BROKEN;
  }
  if (view.v > NEWEST_VERSION) return DECODE_TOO_NEW;
  // Protobuf leaves out zeros, so empty bytes are "valid". A real game always
  // has a version, an id and a state.
  if (view.v == 0 || view.game_id[0] == '\0' ||
      view.state == rawpoker_v1_State_STATE_UNSPECIFIED) {
    return DECODE_BROKEN;
  }

  // Build the new game on the side, and only copy it to `game` when it's done.
  struct game next = {0};
  next.in_hand = view.state != rawpoker_v1_State_STATE_WAITING_FOR_PLAYERS;
  bool is_betting = view.state >= rawpoker_v1_State_STATE_PREFLOP &&
                    view.state <= rawpoker_v1_State_STATE_RIVER;
  next.street = (int)view.state;
  next.pot = view.current_pot;

  next.board_count = view.community_cards_count;
  for (int i = 0; i < next.board_count; i++) {
    next.board[i] = to_card(view.community_cards[i]);
  }

  next.player_count = view.players_count;
  if (next.player_count > PLAYERS_MAX) next.player_count = PLAYERS_MAX;
  for (int i = 0; i < next.player_count; i++) {
    const rawpoker_v1_Player *from = &view.players[i];
    struct player *to = &next.players[i];
    snprintf(to->uid, sizeof to->uid, "%s", from->uid);
    snprintf(to->name, sizeof to->name, "%s", from->name);
    to->chips = from->chips;
    to->bet = from->current_bet;
    to->folded = from->has_folded;
    to->is_turn = is_betting && view.has_current_player_id &&
                  strcmp(from->uid, view.current_player_id) == 0;
  }

  // More than one player can win, when they share the pot or there are side pots.
  for (int w = 0; w < view.winner_hands_count; w++) {
    const rawpoker_v1_Winner *winner = &view.winner_hands[w];
    for (int i = 0; i < next.player_count; i++) {
      struct player *player = &next.players[i];
      if (winner->prize == 0 || strcmp(player->uid, winner->player_uid) != 0) {
        continue;
      }
      next.is_over = true;
      player->prize = winner->prize;
      int kind = winner->has_player_hand ? (int)winner->player_hand.kind : 0;
      if (kind >= HAND_HIGH_CARD && kind <= HAND_STRAIGHT_FLUSH) {
        player->won_with = (enum hand_kind)kind;
      }
    }
  }

  *game = next;
  return DECODE_OK;
}

enum decode_result decode_hand(const uint8_t *bytes, size_t size,
                               struct game *game) {
  rawpoker_v1_MyCards cards = rawpoker_v1_MyCards_init_zero;
  pb_istream_t stream = pb_istream_from_buffer(bytes, size);
  if (!pb_decode(&stream, rawpoker_v1_MyCards_fields, &cards)) {
    return DECODE_BROKEN;
  }
  if (cards.v > NEWEST_VERSION) return DECODE_TOO_NEW;
  if (cards.v == 0 || !cards.has_hand || !cards.hand.has_player_cards ||
      cards.hand.player_cards.cards_count != HAND_MAX) {
    return DECODE_BROKEN;
  }

  for (int i = 0; i < game->player_count; i++) {
    struct player *player = &game->players[i];
    if (strcmp(player->uid, cards.hand.player_uid) != 0) continue;
    for (int c = 0; c < HAND_MAX; c++) {
      player->hand[c] = to_card(cards.hand.player_cards.cards[c]);
    }
  }
  return DECODE_OK;
}
