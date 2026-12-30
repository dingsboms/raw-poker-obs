#ifndef LINK_H
#define LINK_H

#include <stdbool.h>

// What the streamer pastes: a stream key, like "abcdefghij_klmnopqrst-uv", or a
// whole link with the key in it, like https://rawpoker.app/live/?t=...
//
// A key alone means the real server. Only a link can point to a test server.
struct target {
  char host[256];
  char database[64];
  char token[65]; // secret: it shows everyone's cards. Never log it.
};

// Returns false if it isn't a stream key or a stream link.
bool link_parse(const char *link, struct target *target);

// Cuts a link down to the key in it, so we never keep or show the address. Links
// to test servers stay whole, because they need theirs.
void link_shorten(char *link);

#endif
