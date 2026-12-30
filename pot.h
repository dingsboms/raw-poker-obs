#ifndef POT_H
#define POT_H

#include <obs-module.h>

#include "counter.h"
#include "game.h"

#define POT_WIDTH 600
#define POT_HEIGHT 110

// "Pot 150". Not an OBS source of its own, just a part of one.
struct pot {
  bool is_over; // the hand has a winner
  struct counter counter;
  obs_source_t *text;
};

void pot_create(struct pot *pot);
void pot_destroy(struct pot *pot);
void pot_show(struct pot *pot, const struct game *game);
void pot_tick(struct pot *pot, float seconds);
void pot_draw(struct pot *pot, float x, float y);

#endif
