#ifndef BOARD_H
#define BOARD_H

#include <obs-module.h>

#include "game.h"

#define BOARD_WIDTH 1330
#define BOARD_HEIGHT 350

// The community cards. Not an OBS source of its own, just a part of one.
struct board {
  int count;
  obs_source_t *cards[BOARD_MAX];
};

void board_create(struct board *board);
void board_destroy(struct board *board);
void board_show(struct board *board, const struct game *game);
void board_draw(struct board *board, float x, float y);

#endif
