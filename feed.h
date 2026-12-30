#ifndef FEED_H
#define FEED_H

#include <stddef.h>

#include "decode.h"
#include "game.h"

// Understands the messages from the server. It only gets text, so it knows
// nothing about the network.
//
// A message is JSON saying which rows were deleted and inserted. The rows hold
// the protobuf bytes, written as hex: "0801" is the two bytes 8 and 1.

// The win chance is the exception: it comes as a normal number.

#define FEED_SEATS_MAX 16

struct feed_seat {
  char id[256];
  uint8_t bytes[1024];
  size_t size; // 0 means this place is free
};

struct feed_chance {
  char id[256];
  char player_uid[128]; // empty means this place is free
  float chance;
};

struct feed {
  uint8_t view[16384];
  size_t view_size; // 0 means there is no game
  struct feed_seat seats[FEED_SEATS_MAX];
  struct feed_chance chances[FEED_SEATS_MAX];
};

enum feed_result {
  FEED_NOTHING, // not about the game
  FEED_CHANGED,
  FEED_REFUSED, // the server doesn't have the data we asked for
  FEED_BROKEN,
};

// What to send to the server to start getting messages.
extern const char *const feed_subscribe;

void feed_reset(struct feed *feed);
enum feed_result feed_message(struct feed *feed, const char *message);

// The game as it is now. Only call this if view_size isn't 0.
enum decode_result feed_game(const struct feed *feed, struct game *game);

#endif
