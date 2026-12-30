#ifndef LIVE_H
#define LIVE_H

#include <obs-module.h>

#include "connection.h"
#include "game.h"

// The games we follow. Each Raw Poker source has a game of its own, with its own
// stream key. The pot and the players share the game of the source that made
// them: one connection, however many sources there are.
struct live;

// Remembers what a source has already seen. Starts as all zeros.
struct live_seen {
  unsigned connection;
  unsigned show;
};

// Every game has an id, which sources keep in this setting. It isn't secret.
#define LIVE_ID "game_id"
#define LIVE_ID_SIZE 37
// The game of sources from before version 0.2, which all shared one.
#define LIVE_FIRST_ID "first"

// Every source joins when it's created and leaves when it's removed. The first
// one opens the connection, and the last one closes it.
//
// A Raw Poker source uses live_join_table, which gives new ones a game of their
// own. The pieces already know theirs.
struct live *live_join_table(obs_data_t *settings, obs_source_t *source);
struct live *live_join(const char *id);
void live_leave(struct live *live, obs_source_t *source);

const char *live_id(const struct live *live);

// Is there something new? Then it fills in `status` and `game`. Players keep
// their place in `game` for as long as they play: see seating.h.
bool live_poll(struct live *live, struct live_seen *seen,
               enum connection_status *status, struct game *game);

// Gives this player their old place back after a restart. `place` 0 is the first.
void live_restore_place(struct live *live, int place, const char *uid);

// What to tell the streamer when there's no game to show.
const char *live_message(enum connection_status status);

// The setting with the link. `live` and `source` can be NULL.
void live_add_link(struct live *live, obs_properties_t *props,
                   obs_source_t *source);
void live_update(struct live *live, obs_data_t *settings);

// Takes the link out before OBS saves the settings. It's a secret, and people
// share their scene files. We keep it in a file of our own instead.
void live_save(struct live *live, obs_data_t *settings);

#endif
