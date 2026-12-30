#ifndef ARRANGE_H
#define ARRANGE_H

#include <obs-module.h>

// A piece, and where it goes on the table, in the table's own pixels.
struct place {
  const char *id;   // which kind of source, e.g. "raw_poker_seat"
  const char *name; // what to call it, e.g. "Pot" or "Mia"
  int seat;         // 0 if it isn't a seat
  float x;
  float y;
  bool is_wanted;
};

// Adds the wanted pieces to every scene with `table` in it, right on top of
// where the table shows them. Pieces that are already there stay where the
// streamer put them. `game` says which game they belong to: see live.h.
//
// With `move_table`, the table itself moves to its own place, `x` and `y`. It's
// for when it goes from showing everything to showing only its own part.
//
// Returns false if the table isn't directly in any scene.
bool arrange_pieces(obs_source_t *table, const char *game,
                    const struct place *places, int count, bool move_table,
                    float x, float y);

#endif
