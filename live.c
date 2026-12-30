#include "live.h"

#include <stdio.h>
#include <string.h>
#include <util/platform.h>
#include <util/threading.h>

#ifndef _WIN32
#include <sys/stat.h>
#endif

#include "action.h"
#include "link.h"
#include "sample.h"
#include "seating.h"

#define LINK_SIZE 1024

// `static` outside a function: one copy for the whole plugin, which only this
// file can see. Several threads use it, so only touch it with the mutex held.
static struct {
  pthread_mutex_t mutex;
  int users; // how many sources are using the connection
  struct connection *connection;
  bool is_loaded;
  char link[LINK_SIZE];

  char show[32];      // "live", or the name of a test moment
  unsigned show_number; // goes up when `show` changes
  struct game sample;
  struct seating seating;
} live = {
    .mutex = PTHREAD_MUTEX_INITIALIZER,
    .show = "live",
    .show_number = 1,
};

static bool is_live(void) {
  return strcmp(live.show, "live") == 0;
}

// --- The file with the link --------------------------------------------------

static void load_link(void) {
  char *path = obs_module_config_path("link.txt");
  char *link = path != NULL ? os_quick_read_utf8_file(path) : NULL;
  if (link != NULL) snprintf(live.link, sizeof live.link, "%s", link);
  link_shorten(live.link); // older versions saved the whole link
  bfree(link);
  bfree(path);
}

static void save_link(void) {
  char *folder = obs_module_config_path("");
  char *path = obs_module_config_path("link.txt");
  if (folder != NULL && path != NULL) {
    os_mkdirs(folder);
    if (!os_quick_write_utf8_file(path, live.link, strlen(live.link), false)) {
      blog(LOG_WARNING, "[raw-poker] can't save the stream key");
    }
#ifndef _WIN32
    chmod(path, 0600); // only this user of the computer may read it
#endif
  }
  bfree(folder);
  bfree(path);
}

// --- Sharing the connection --------------------------------------------------

void live_join(void) {
  pthread_mutex_lock(&live.mutex);
  if (!live.is_loaded) {
    load_link();
    live.is_loaded = true;
  }
  live.users++;
  if (live.users == 1) {
    live.connection = connection_create();
    connection_set_link(live.connection, is_live() ? live.link : "");
  }
  pthread_mutex_unlock(&live.mutex);
}

void live_leave(void) {
  struct connection *unused = NULL;
  pthread_mutex_lock(&live.mutex);
  live.users--;
  if (live.users == 0) {
    unused = live.connection;
    live.connection = NULL;
  }
  pthread_mutex_unlock(&live.mutex);

  // This can take a moment, so don't make the others wait for the mutex.
  if (unused != NULL) connection_destroy(unused);
}

bool live_poll(struct live_seen *seen, enum connection_status *status,
               struct game *game) {
  pthread_mutex_lock(&live.mutex);
  bool is_new = false;
  if (seen->show != live.show_number) {
    seen->show = live.show_number;
    seen->connection = 0; // look at the connection again from the start
    is_new = true;
  }
  if (is_live()) {
    is_new = connection_poll(live.connection, &seen->connection, status, game);
  } else if (is_new) {
    *status = CONNECTION_LIVE;
    *game = live.sample;
  }
  if (is_new && *status == CONNECTION_LIVE) {
    seating_arrange(&live.seating, game);
  }
  pthread_mutex_unlock(&live.mutex);
  return is_new;
}

void live_restore_place(int place, const char *uid) {
  pthread_mutex_lock(&live.mutex);
  char *saved = live.seating.uids[place];
  if (saved[0] == '\0') {
    snprintf(saved, sizeof live.seating.uids[place], "%s", uid);
  }
  pthread_mutex_unlock(&live.mutex);
}

const char *live_message(enum connection_status status) {
  switch (status) {
  case CONNECTION_NO_LINK: return "Paste your stream key";
  case CONNECTION_BAD_LINK: return "That's not a Raw Poker stream key";
  case CONNECTION_CONNECTING: return "Connecting...";
  case CONNECTION_INACTIVE_LINK: return "This stream key is no longer active";
  case CONNECTION_WAITING: return "Waiting for the game...";
  case CONNECTION_OLD_PLUGIN: return "Please update the Raw Poker plugin";
  case CONNECTION_OLD_SERVER: return "Raw Poker doesn't support this yet";
  case CONNECTION_LIVE: break; // the game is shown instead
  }
  return "";
}

// --- The settings ------------------------------------------------------------

// Puts what we use right now in the settings, as defaults. The settings window
// shows defaults, but OBS doesn't save them. And it lets live_update tell them
// from something the streamer typed.
static void set_defaults(obs_data_t *settings) {
  pthread_mutex_lock(&live.mutex);
  obs_data_set_default_string(settings, "link", live.link);
  obs_data_set_default_string(settings, "show", live.show);
  pthread_mutex_unlock(&live.mutex);
}

void live_add_link(obs_properties_t *props, obs_source_t *source) {
  if (source != NULL) {
    obs_data_t *settings = obs_source_get_settings(source);
    set_defaults(settings);
    obs_data_release(settings);
  }

  // A password field, so the link stays hidden if this window is on stream.
  // Anyone who has it can see everyone's cards.
  obs_properties_add_text(props, "link", "Stream key",
                          OBS_TEXT_PASSWORD);
  obs_properties_add_text(
      props, "help",
      "In your game in Raw Poker, tap the game code, then Stream to OBS.\n"
      "A stream link works too.",
      OBS_TEXT_INFO);
}

void live_update(obs_data_t *settings) {
  pthread_mutex_lock(&live.mutex);

  // Only look at what the streamer changed in this source. An empty link is a
  // change too: it means they removed it.
  const char *link = obs_data_get_string(settings, "link");
  if (obs_data_has_user_value(settings, "link") &&
      strcmp(link, live.link) != 0) {
    snprintf(live.link, sizeof live.link, "%s", link);
    link_shorten(live.link);
    seating_new_game(&live.seating);
    struct target target;
    if (link[0] == '\0' || link_parse(link, &target)) save_link();
  }

  // Not in the window: only qa/qa.sh sets this, to show a test moment.
  struct game next;
  const char *show = obs_data_get_string(settings, "show");
  if (obs_data_has_user_value(settings, "show") &&
      strcmp(show, live.show) != 0 &&
      (strcmp(show, "live") == 0 || sample_load(show, &next))) {
    if (strcmp(show, "live") != 0) {
      action_find(&live.sample, &next);
      live.sample = next;
    }
    snprintf(live.show, sizeof live.show, "%s", show);
    live.show_number++;
  }

  if (live.connection != NULL) {
    connection_set_link(live.connection, is_live() ? live.link : "");
  }
  pthread_mutex_unlock(&live.mutex);
}

void live_save(obs_data_t *settings) {
  // OBS waits for the next frame before it calls update. If it saves before
  // that, this is our last chance to see what the streamer changed.
  live_update(settings);
  obs_data_unset_user_value(settings, "link");
  obs_data_unset_user_value(settings, "show");
  set_defaults(settings);
}
