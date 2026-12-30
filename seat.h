#ifndef SEAT_H
#define SEAT_H

#include <obs-module.h>

#include "counter.h"
#include "game.h"

#define SEAT_WIDTH 380
#define SEAT_PANEL_HEIGHT 130
#define SEAT_BANNER_HEIGHT 44 // below the panel, for "Bet 20" or "Winner"
#define SEAT_HEIGHT (SEAT_PANEL_HEIGHT + SEAT_BANNER_HEIGHT)

// How long chips take to count up or down.
#define WIN_SECONDS 1.5f
#define BET_SECONDS 0.4f

// One player's box: two cards, name, chips and win chance. Not an OBS source of
// its own, just a part of one.
struct seat {
  char uid[128]; // whose seat it is
  bool is_turn;
  bool is_folded;
  bool is_out;
  bool has_cards;
  bool has_chance;
  float win_chance; // from 0 to 1
  bool is_winner;
  bool is_loser;

  // What the banner says. It stays the same while the banner slides away.
  uint32_t banner_color;
  uint32_t banner_amount; // 0 for no chip
  unsigned action_number; // the last action we have shown
  bool is_action_current;
  float action_age; // seconds since they did it

  struct counter chip_counter;
  float banner; // 0 is hidden, 1 is all the way out
  float shade;  // 0 is normal, 1 is as dark as a loser gets
  float glow;   // seconds since they won

  obs_source_t *cards[HAND_MAX];
  obs_source_t *name;
  obs_source_t *chips;
  obs_source_t *chance; // "45%", or "+150" for a winner
  obs_source_t *banner_text; // "Bet 20", or "Winner - Two pair"
};

void seat_create(struct seat *seat);
void seat_destroy(struct seat *seat);

// Makes the seat match the player, who is one of the players in `game`.
void seat_show(struct seat *seat, const struct player *player,
               const struct game *game);

// Moves the animations forward. Call it for every frame.
void seat_tick(struct seat *seat, float seconds);
void seat_draw(struct seat *seat, float x, float y);

#endif
