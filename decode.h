#ifndef DECODE_H
#define DECODE_H

#include <stddef.h>

#include "game.h"

// Turns protobuf bytes from Raw Poker into our own structs. If anything is
// wrong with the bytes, `game` is left exactly as it was.

enum decode_result {
  DECODE_OK,
  DECODE_BROKEN,  // not valid data
  DECODE_TOO_NEW, // made for a newer version of this plugin
};

// Replaces the whole game. Every hand is face down until decode_hand is called.
enum decode_result decode_game(const uint8_t *bytes, size_t size,
                               struct game *game);

// Fills in one player's two cards. Ignored if that player isn't in the game.
enum decode_result decode_hand(const uint8_t *bytes, size_t size,
                               struct game *game);

#endif
