#ifndef SAMPLE_H
#define SAMPLE_H

#include "game.h"

// Loads a saved moment, e.g. "flop", from the samples folder. Stands in for a
// real connection until we have one. Returns false and logs why if it fails.
bool sample_load(const char *name, struct game *game);

#endif
