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

struct live {
  struct live *next; // a linked list: each game points to the next one
  char id[LIVE_ID_SIZE];
  int users;           // how many sources are using it
  obs_source_t *table; // the Raw Poker source it belongs to, or NULL
  struct connection *connection;
  char link[LINK_SIZE];

  char show[32];        // "live", or the name of a test moment
  unsigned show_number; // goes up when `show` changes
  struct game sample;
  struct seating seating;
};

// `static` outside a function: one copy for the whole plugin, which only this
// file can see. Several threads use the games, so only touch them with the mutex
// held.
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static struct live *games = NULL;

static bool is_live(const struct live *live) {
  return strcmp(live->show, "live") == 0;
}

// --- The file with the link --------------------------------------------------

// The id becomes part of a file name, and it can come from a scene file that
// somebody else made. So only accept what we could have made ourselves.
static bool is_good_id(const char *id) {
  if (strcmp(id, LIVE_FIRST_ID) == 0) return true;
  return strlen(id) == LIVE_ID_SIZE - 1 &&
         strspn(id, "0123456789abcdef-") == LIVE_ID_SIZE - 1;
}

// Free it with bfree.
static char *link_path(const struct live *live) {
  if (strcmp(live->id, LIVE_FIRST_ID) == 0) {
    return obs_module_config_path("link.txt");
  }
  char name[LIVE_ID_SIZE + 16];
  snprintf(name, sizeof name, "link-%s.txt", live->id);
  return obs_module_config_path(name);
}

static void load_link(struct live *live) {
  char *path = link_path(live);
  char *link = path != NULL && os_file_exists(path)
                   ? os_quick_read_utf8_file(path)
                   : NULL;
  if (link != NULL) snprintf(live->link, sizeof live->link, "%s", link);
  link_shorten(live->link); // older versions saved the whole link
  bfree(link);
  bfree(path);
}

static void save_link(const struct live *live) {
  char *folder = obs_module_config_path("");
  char *path = link_path(live);
  if (folder != NULL && path != NULL) {
    os_mkdirs(folder);
    if (!os_quick_write_utf8_file(path, live->link, strlen(live->link),
                                  false)) {
      blog(LOG_WARNING, "[raw-poker] can't save the stream key");
    }
#ifndef _WIN32
    chmod(path, 0600); // only this user of the computer may read it
#endif
  }
  bfree(folder);
  bfree(path);
}

// --- Joining and leaving -----------------------------------------------------

// Call these two with the mutex held.
static struct live *find(const char *id) {
  for (struct live *live = games; live != NULL; live = live->next) {
    if (strcmp(live->id, id) == 0) return live;
  }
  return NULL;
}

static struct live *join(const char *id) {
  struct live *live = find(id);
  if (live == NULL) {
    live = bzalloc(sizeof(struct live));
    snprintf(live->id, sizeof live->id, "%s", id);
    snprintf(live->show, sizeof live->show, "live");
    live->show_number = 1;
    load_link(live);
    live->connection = connection_create();
    connection_set_link(live->connection, live->link);
    live->next = games;
    games = live;
  }
  live->users++;
  return live;
}

struct live *live_join(const char *id) {
  pthread_mutex_lock(&mutex);
  struct live *live = join(is_good_id(id) ? id : LIVE_FIRST_ID);
  pthread_mutex_unlock(&mutex);
  return live;
}

struct live *live_join_table(obs_data_t *settings, obs_source_t *source) {
  pthread_mutex_lock(&mutex);
  char id[LIVE_ID_SIZE] = "";
  const char *saved = obs_data_get_string(settings, LIVE_ID);
  if (is_good_id(saved)) {
    snprintf(id, sizeof id, "%s", saved);
  } else if (obs_data_has_user_value(settings, "placed")) {
    snprintf(id, sizeof id, LIVE_FIRST_ID); // saved by an older version
  }

  // OBS makes private copies in studio mode, which have to show the same game.
  // But when the streamer copies a source, the copy becomes a new game.
  bool is_private = obs_obj_is_private(source);
  struct live *original = find(id);
  if (!is_private && original != NULL && original->table != NULL &&
      strcmp(id, LIVE_FIRST_ID) != 0) {
    id[0] = '\0';
    obs_data_unset_user_value(settings, "link");
    obs_data_unset_user_value(settings, "accepted");
    obs_data_unset_user_value(settings, "placed");
  }
  if (id[0] == '\0') {
    char *uuid = os_generate_uuid();
    snprintf(id, sizeof id, "%s", uuid);
    bfree(uuid);
  }

  obs_data_set_string(settings, LIVE_ID, id);
  struct live *live = join(id);
  if (!is_private && live->table == NULL) live->table = source;
  pthread_mutex_unlock(&mutex);
  return live;
}

void live_leave(struct live *live, obs_source_t *source) {
  pthread_mutex_lock(&mutex);
  if (live->table == source) live->table = NULL;
  live->users--;
  bool is_last = live->users == 0;
  if (is_last) {
    // Take it out of the list: whatever pointed to it now points to the next.
    struct live **link = &games;
    while (*link != live) link = &(*link)->next;
    *link = live->next;
  }
  pthread_mutex_unlock(&mutex);

  // This can take a moment, so don't make the others wait for the mutex.
  if (is_last) {
    connection_destroy(live->connection);
    bfree(live);
  }
}

const char *live_id(const struct live *live) {
  return live->id; // never changes, so it doesn't need the mutex
}

bool live_poll(struct live *live, struct live_seen *seen,
               enum connection_status *status, struct game *game) {
  pthread_mutex_lock(&mutex);
  bool is_new = false;
  if (seen->show != live->show_number) {
    seen->show = live->show_number;
    seen->connection = 0; // look at the connection again from the start
    is_new = true;
  }
  if (is_live(live)) {
    is_new = connection_poll(live->connection, &seen->connection, status, game);
  } else if (is_new) {
    *status = CONNECTION_LIVE;
    *game = live->sample;
  }
  if (is_new && *status == CONNECTION_LIVE) {
    seating_arrange(&live->seating, game);
  }
  pthread_mutex_unlock(&mutex);
  return is_new;
}

void live_restore_place(struct live *live, int place, const char *uid) {
  pthread_mutex_lock(&mutex);
  char *saved = live->seating.uids[place];
  if (saved[0] == '\0') {
    snprintf(saved, sizeof live->seating.uids[place], "%s", uid);
  }
  pthread_mutex_unlock(&mutex);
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
static void set_defaults(struct live *live, obs_data_t *settings) {
  pthread_mutex_lock(&mutex);
  obs_data_set_default_string(settings, "link", live->link);
  obs_data_set_default_string(settings, "show", live->show);
  pthread_mutex_unlock(&mutex);
}

void live_add_link(struct live *live, obs_properties_t *props,
                   obs_source_t *source) {
  if (live != NULL && source != NULL) {
    obs_data_t *settings = obs_source_get_settings(source);
    set_defaults(live, settings);
    obs_data_release(settings);
  }

  // A password field, so the link stays hidden if this window is on stream.
  // Anyone who has it can see everyone's cards.
  obs_properties_add_text(props, "link", "Stream key",
                          OBS_TEXT_PASSWORD);
  obs_properties_add_text(
      props, "help",
      "In your game in Raw Poker, open the menu at the top right and choose\n"
      "Stream this game.\n"
      "A stream link works too.",
      OBS_TEXT_INFO);
}

void live_update(struct live *live, obs_data_t *settings) {
  pthread_mutex_lock(&mutex);

  // Only look at what the streamer changed in this source. An empty link is a
  // change too: it means they removed it.
  const char *link = obs_data_get_string(settings, "link");
  if (obs_data_has_user_value(settings, "link") &&
      strcmp(link, live->link) != 0) {
    snprintf(live->link, sizeof live->link, "%s", link);
    link_shorten(live->link);
    seating_new_game(&live->seating);
    struct target target;
    if (link[0] == '\0' || link_parse(link, &target)) save_link(live);
  }

  // Not in the window: only qa/qa.sh sets this, to show a test moment.
  struct game next;
  const char *show = obs_data_get_string(settings, "show");
  if (obs_data_has_user_value(settings, "show") &&
      strcmp(show, live->show) != 0 &&
      (strcmp(show, "live") == 0 || sample_load(show, &next))) {
    if (strcmp(show, "live") != 0) {
      action_find(&live->sample, &next);
      live->sample = next;
    }
    snprintf(live->show, sizeof live->show, "%s", show);
    live->show_number++;
  }

  connection_set_link(live->connection, is_live(live) ? live->link : "");
  pthread_mutex_unlock(&mutex);
}

void live_save(struct live *live, obs_data_t *settings) {
  // OBS waits for the next frame before it calls update. If it saves before
  // that, this is our last chance to see what the streamer changed.
  live_update(live, settings);
  obs_data_unset_user_value(settings, "link");
  obs_data_unset_user_value(settings, "show");
  set_defaults(live, settings);
}
