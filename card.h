#ifndef CARD_H
#define CARD_H

#include <obs-module.h>

#include "game.h"

// The card source, ready to register with OBS.
// extern: "this variable exists, but it lives in a .c file" (card.c).
extern struct obs_source_info card_info;

// A card for use inside another source, like the table. Starts face down.
// Give it back with obs_source_release.
obs_source_t *card_new(int width, int height);
// A faint frame where a card will be dealt.
void card_slot_draw(float x, float y, float width, float height);
void card_show(obs_source_t *card, struct playing_card value);

#endif
