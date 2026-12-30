#ifndef PIECES_H
#define PIECES_H

#include <obs-module.h>

// The parts of the table as sources of their own, so that streamers can put
// each one where they want. The community cards are the Raw Poker source
// itself: see table.h.
extern struct obs_source_info pot_piece_info;
extern struct obs_source_info seat_piece_info;

#endif
