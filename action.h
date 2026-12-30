#ifndef ACTION_H
#define ACTION_H

#include "game.h"

// The server doesn't tell us who checked or called. But if we compare the game
// with how it was just before, we can see it.
//
// Fills in the actions in `now`. `before` is the last game we saw, all zeros if
// there is none.
void action_find(const struct game *before, struct game *now);

#endif
