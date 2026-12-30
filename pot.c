#include "pot.h"

#include <stdio.h>

#include "chips.h"
#include "seat.h"
#include "text.h"

#define WHITE 0xFFFFFFFF

static void set_text(struct pot *pot) {
  char words[32];
  snprintf(words, sizeof words, "Pot %u", counter_value(&pot->counter));
  text_set(pot->text, words, WHITE);
}

void pot_create(struct pot *pot) {
  pot->text = text_create(100);
  set_text(pot);
}

void pot_destroy(struct pot *pot) {
  obs_source_release(pot->text);
}

// The server adds bets to the pot when the street is over. We count them right
// away, like the app does, so the number grows with every bet.
static uint32_t with_bets(const struct game *game) {
  uint32_t total = game->pot;
  for (int i = 0; i < game->player_count; i++) total += game->players[i].bet;
  return total;
}

void pot_show(struct pot *pot, const struct game *game) {
  if (game->is_over && !pot->is_over) {
    // The server has already emptied the pot. Show it running out, just as
    // fast as the winners' chips go up.
    uint32_t won = 0;
    for (int i = 0; i < game->player_count; i++) won += game->players[i].prize;
    counter_run(&pot->counter, won, game->pot, WIN_SECONDS);
  } else {
    counter_go_to(&pot->counter, game->is_over ? game->pot : with_bets(game),
                  BET_SECONDS);
  }
  pot->is_over = game->is_over;
  set_text(pot);
}

void pot_tick(struct pot *pot, float seconds) {
  if (counter_tick(&pot->counter, seconds)) set_text(pot);
}

void pot_draw(struct pot *pot, float x, float y) {
  // Chips and text together in the middle.
  uint32_t amount = counter_value(&pot->counter);
  float chips = stacks_width(amount) + 20; // some air before the text
  float text = text_width(pot->text, POT_WIDTH - chips, POT_HEIGHT);
  float left = x + (POT_WIDTH - chips - text) / 2;
  stacks_draw(amount, left, y + POT_HEIGHT - 8);
  text_draw(pot->text, left + chips, y, text, POT_HEIGHT, ALIGN_LEFT);
}
