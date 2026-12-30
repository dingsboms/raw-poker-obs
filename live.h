#ifndef LIVE_H
#define LIVE_H

#include <obs-module.h>

#include "connection.h"
#include "game.h"

// The one game that every Raw Poker source shows. They share one link and one
// connection, however many sources there are.

// Remembers what a source has already seen. Starts as all zeros.
struct live_seen {
  unsigned connection;
  unsigned show;
};

// Every source calls live_join when it's created and live_leave when it's
// removed. The first one opens the connection, and the last one closes it.
void live_join(void);
void live_leave(void);

// Is there something new? Then it fills in `status` and `game`. Players keep
// their place in `game` for as long as they play: see seating.h.
bool live_poll(struct live_seen *seen, enum connection_status *status,
               struct game *game);

// Gives this player their old place back after a restart. `place` 0 is the first.
void live_restore_place(int place, const char *uid);

// What to tell the streamer when there's no game to show.
const char *live_message(enum connection_status status);

// The setting with the link.
void live_add_link(obs_properties_t *props, obs_source_t *source);
void live_update(obs_data_t *settings);

// Takes the link out before OBS saves the settings. It's a secret, and people
// share their scene files. We keep it in a file of our own instead.
void live_save(obs_data_t *settings);

#endif
