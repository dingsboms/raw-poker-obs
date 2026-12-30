#ifndef CHIPS_H
#define CHIPS_H

#include <stdint.h>

// Poker chips. These are only pictures: the numbers are in game.h.

// One chip seen from above, in the colour that a bet of this size would have.
void chip_draw(uint32_t amount, float x, float y, float size);

// The amount as stacks of chips, the most valuable ones first, standing on a
// floor at `bottom`. No chips at all is one faint chip.
void stacks_draw(uint32_t amount, float x, float bottom);
float stacks_width(uint32_t amount);

#define STACK_WIDTH 62

#endif
