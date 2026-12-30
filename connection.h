#ifndef CONNECTION_H
#define CONNECTION_H

#include <stdbool.h>

#include "game.h"

// Follows a live game in the background, on its own thread, so that waiting for
// the network never freezes OBS's video.

enum connection_status {
  CONNECTION_NO_LINK,
  CONNECTION_BAD_LINK,
  CONNECTION_CONNECTING,
  CONNECTION_INACTIVE_LINK, // the stream was stopped, or the link was replaced
  CONNECTION_WAITING,       // connected, but there's no game to show yet
  CONNECTION_LIVE,
  CONNECTION_OLD_PLUGIN,
  CONNECTION_OLD_SERVER,
};

struct connection;

struct connection *connection_create(void);
void connection_destroy(struct connection *connection); // waits for the thread

// Returns at once; the thread does the work. An empty link disconnects.
void connection_set_link(struct connection *connection, const char *link);

// Is there something new since `seen`? Then it fills in `status` and `game`,
// and updates `seen`. `game` is empty unless the status is CONNECTION_LIVE.
bool connection_poll(struct connection *connection, unsigned *seen,
                     enum connection_status *status, struct game *game);

#endif
