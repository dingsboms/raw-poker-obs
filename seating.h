#ifndef SEATING_H
#define SEATING_H

#include "game.h"

// Remembers who has which place on the stream, so that people don't move around
// when someone else joins or leaves. A streamer may have put Ola's box right
// next to Ola's webcam. Starts as all zeros.
struct seating {
  char uids[PLAYERS_MAX][sizeof(((struct player *)0)->uid)]; // "" for nobody
  struct player last[PLAYERS_MAX]; // how we last saw them in this game
};

// Moves the players in `game` to their own places. Someone new gets the first
// place whose player isn't in the game any more. The places in between can be
// empty: then the player there has no uid.
//
// The server drops people who lose all their chips when it deals again. They stay
// in `game` as players who are out, until someone new needs the place.
void seating_arrange(struct seating *seating, struct game *game);

// Another game: nobody from the last one is out in this one.
void seating_new_game(struct seating *seating);

// Is there someone in this place?
bool seating_is_taken(const struct game *game, int place);

#endif
