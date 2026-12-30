#ifndef GAME_H
#define GAME_H

#include <stdbool.h>
#include <stdint.h>

// What we know about a poker game. Nothing in here knows about OBS, protobuf or
// the network. The numbers are the same as in Raw Poker's game.proto.

#define BOARD_MAX 5
#define PLAYERS_MAX 8
#define HAND_MAX 2

enum suit {
  SUIT_UNKNOWN = 0,
  SUIT_HEARTS = 1,
  SUIT_DIAMONDS = 2,
  SUIT_CLUBS = 3,
  SUIT_SPADES = 4,
};

// All zeros means a card we can't see, drawn face down.
struct playing_card {
  enum suit suit;
  int rank; // 2 to 14: jack is 11, queen 12, king 13, ace 14
};

// The best hand someone has. Also the same numbers as in game.proto.
enum hand_kind {
  HAND_UNKNOWN = 0,
  HAND_HIGH_CARD = 1,
  HAND_PAIR = 2,
  HAND_TWO_PAIR = 3,
  HAND_THREE_OF_A_KIND = 4,
  HAND_STRAIGHT = 5,
  HAND_FLUSH = 6,
  HAND_FULL_HOUSE = 7,
  HAND_FOUR_OF_A_KIND = 8,
  HAND_STRAIGHT_FLUSH = 9,
};

enum action {
  ACTION_NONE,
  ACTION_BLIND,
  ACTION_CHECK,
  ACTION_CALL,
  ACTION_BET,
  ACTION_RAISE,
  ACTION_ALL_IN,
  ACTION_FOLD,
};

struct player {
  char uid[128];
  char name[256];
  uint32_t chips;
  uint32_t bet; // on this street, already taken from `chips`
  bool folded;
  bool is_turn;
  bool is_out; // lost all their chips. The server has dropped them: see seating.h
  struct playing_card hand[HAND_MAX];
  bool has_win_chance;
  float win_chance; // from 0 to 1
  uint32_t prize; // what they just won, already in `chips`. 0 if they didn't
  enum hand_kind won_with; // unknown if they won without showing

  // What they did last. We work this out ourselves, in action.c.
  enum action action;
  uint32_t action_amount;
  unsigned action_number; // goes up every time they do something
  bool is_action_current; // was it on this street?
};

struct game {
  bool in_hand; // cards have been dealt
  bool is_over; // the hand has a winner
  int street; // goes up from pre-flop to flop, turn, river and showdown
  struct playing_card board[BOARD_MAX];
  int board_count; // how many of them are dealt so far: 0, 3, 4 or 5
  uint32_t pot;
  struct player players[PLAYERS_MAX];
  int player_count;
};

#endif
