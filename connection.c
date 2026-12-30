#include "connection.h"

#include <cJSON.h>
#include <curl/curl.h>
#include <obs-module.h>
#include <stdio.h>
#include <string.h>
#include <util/threading.h>

#include "action.h"
#include "feed.h"
#include "link.h"
#include "websocket.h"

#define LINK_SIZE 1024
#define FIRST_RETRY_MS 1000
#define LONGEST_RETRY_MS 30000
#define INACTIVE_RETRY_MS 15000

struct connection {
  pthread_t thread;
  bool has_thread;
  os_event_t *wake; // rings when the thread should look up from what it's doing

  // Two threads use these. Only touch them while holding the mutex, so that one
  // never reads while the other is halfway through writing.
  pthread_mutex_t mutex;
  bool stopping;
  char link[LINK_SIZE];
  unsigned link_number; // goes up when the link changes
  unsigned revision;    // goes up when status or game changes
  enum connection_status status;
  struct game game;

  // Only the background thread uses these.
  unsigned current_link; // the link_number it's working on
  char identity[2048];   // who we are to the server
  struct feed feed;
  struct game last_game; // to compare the next one with
};

// Has the user changed the link or removed the table?
static bool interrupted(struct connection *connection) {
  pthread_mutex_lock(&connection->mutex);
  bool result = connection->stopping ||
                connection->link_number != connection->current_link;
  pthread_mutex_unlock(&connection->mutex);
  return result;
}

// Hands something new to the table. `game` is NULL when there's none.
static void publish(struct connection *connection,
                    enum connection_status status, const struct game *game) {
  static const struct game no_game = {0};
  pthread_mutex_lock(&connection->mutex);
  // Old news if the user has just pasted another link.
  if (connection->link_number == connection->current_link) {
    connection->status = status;
    connection->game = game != NULL ? *game : no_game;
    connection->revision++;
  }
  pthread_mutex_unlock(&connection->mutex);
}

// --- Talking to the server ---------------------------------------------------

struct reply {
  char text[8192];
  size_t size;
};

// curl calls this with each piece of the answer.
static size_t on_reply(char *data, size_t size, size_t count, void *user) {
  struct reply *reply = user;
  size_t length = size * count;
  if (length >= sizeof reply->text - reply->size) return 0; // too big: give up
  memcpy(reply->text + reply->size, data, length);
  reply->size += length;
  reply->text[reply->size] = '\0';
  return length;
}

// curl calls this now and then while it works. Returning 1 makes it give up.
static int on_progress(void *user, curl_off_t a, curl_off_t b, curl_off_t c,
                       curl_off_t d) {
  UNUSED_PARAMETER(a);
  UNUSED_PARAMETER(b);
  UNUSED_PARAMETER(c);
  UNUSED_PARAMETER(d);
  return interrupted(user) ? 1 : 0;
}

static CURL *new_request(struct connection *connection, const char *url,
                         struct curl_slist *headers) {
  CURL *curl = curl_easy_init();
  if (curl == NULL) return NULL;
  curl_easy_setopt(curl, CURLOPT_URL, url);
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L); // needed when using threads
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);
  curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
  curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, on_progress);
  curl_easy_setopt(curl, CURLOPT_XFERINFODATA, connection);
  return curl;
}

static struct curl_slist *add_identity(struct curl_slist *headers,
                                       const struct connection *connection) {
  char header[2100];
  snprintf(header, sizeof header, "Authorization: Bearer %s",
           connection->identity);
  return curl_slist_append(headers, header);
}

// Returns the HTTP status, e.g. 200, or 0 if we got no answer.
static long post(struct connection *connection, const char *url,
                 const char *body, struct reply *reply) {
  reply->size = 0;
  reply->text[0] = '\0';

  struct curl_slist *headers =
      curl_slist_append(NULL, "Content-Type: application/json");
  if (connection->identity[0] != '\0') {
    headers = add_identity(headers, connection);
  }

  long status = 0;
  CURL *curl = new_request(connection, url, headers);
  if (curl != NULL) {
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_reply);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, reply);
    if (curl_easy_perform(curl) == CURLE_OK) {
      curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    }
    curl_easy_cleanup(curl);
  }
  curl_slist_free_all(headers);
  return status;
}

// Step 1: ask the server for an identity, a kind of anonymous account.
static bool get_identity(struct connection *connection,
                         const struct target *target) {
  if (connection->identity[0] != '\0') return true;

  char url[512];
  struct reply reply;
  snprintf(url, sizeof url, "%s/v1/identity", target->host);
  if (post(connection, url, "", &reply) != 200) return false;

  cJSON *json = cJSON_Parse(reply.text);
  const char *token = cJSON_GetStringValue(cJSON_GetObjectItem(json, "token"));
  // It goes in a header, so it can't have line breaks in it.
  if (token != NULL && strlen(token) < sizeof connection->identity &&
      strpbrk(token, " \r\n") == NULL) {
    snprintf(connection->identity, sizeof connection->identity, "%s", token);
  }
  cJSON_Delete(json);
  return connection->identity[0] != '\0';
}

enum watch_result { WATCH_OK, WATCH_FAILED, WATCH_INACTIVE };

// Step 2: trade the secret from the link for access to that game.
static enum watch_result watch_game(struct connection *connection,
                                    const struct target *target) {
  char url[512];
  char body[80];
  struct reply reply;
  snprintf(url, sizeof url, "%s/v1/database/%s/call/watch_broadcast",
           target->host, target->database);
  snprintf(body, sizeof body, "[\"%s\"]", target->token);

  long status = post(connection, url, body, &reply);
  if (status == 200) return WATCH_OK;
  if (status == 401) connection->identity[0] = '\0'; // get a new one next time
  if (strstr(reply.text, "not active") != NULL) return WATCH_INACTIVE;
  if (status != 0) {
    blog(LOG_WARNING, "[raw-poker] the server answered %ld", status);
  }
  return WATCH_FAILED;
}

static bool should_stop(void *user) {
  return interrupted(user);
}

// Step 3: open a WebSocket and ask for the game, and everything new about it.
static struct websocket *open_socket(struct connection *connection,
                                     const struct target *target, CURL *curl) {
  curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L); // notice a dead network
  curl_easy_setopt(curl, CURLOPT_TCP_KEEPIDLE, 15L);
  curl_easy_setopt(curl, CURLOPT_TCP_KEEPINTVL, 5L);

  char path[128];
  snprintf(path, sizeof path, "/v1/database/%s/subscribe", target->database);
  struct websocket *socket =
      websocket_open(curl, path, "v1.json.spacetimedb", connection->identity,
                     should_stop, connection);
  if (socket != NULL && !websocket_send(socket, feed_subscribe)) {
    websocket_close(socket);
    return NULL;
  }
  return socket;
}

// Handles one whole message. Returns false if we should disconnect.
static bool handle_message(struct connection *connection, const char *message) {
  enum feed_result result = feed_message(&connection->feed, message);
  if (result == FEED_NOTHING) return true;
  if (result == FEED_REFUSED) {
    blog(LOG_WARNING, "[raw-poker] the server has no protobuf views yet");
    publish(connection, CONNECTION_OLD_SERVER, NULL);
    return false;
  }
  if (result == FEED_BROKEN) {
    blog(LOG_WARNING, "[raw-poker] got a message we can't read");
    return false;
  }

  if (connection->feed.view_size == 0) {
    publish(connection, CONNECTION_WAITING, NULL);
    return true;
  }
  struct game game = {0};
  switch (feed_game(&connection->feed, &game)) {
  case DECODE_OK:
    action_find(&connection->last_game, &game);
    connection->last_game = game;
    publish(connection, CONNECTION_LIVE, &game);
    return true;
  case DECODE_TOO_NEW:
    blog(LOG_WARNING, "[raw-poker] this plugin needs an update");
    publish(connection, CONNECTION_OLD_PLUGIN, NULL);
    return false;
  default:
    blog(LOG_WARNING, "[raw-poker] got a game we can't read");
    return false;
  }
}

// Reads messages until something goes wrong or we're interrupted. Returns true
// if at least one message was fine.
static bool read_messages(struct connection *connection,
                          struct websocket *socket) {
  bool worked = false;
  while (!interrupted(connection)) {
    const char *message = NULL;
    enum websocket_result result = websocket_read(socket, &message);
    if (result == WEBSOCKET_CLOSED) break;
    if (result == WEBSOCKET_NOTHING) continue;
    if (!handle_message(connection, message)) break;
    worked = true;
  }
  return worked;
}

// --- The background thread ---------------------------------------------------

// Connects and stays connected as long as it can. Returns how long to wait
// before trying again, in milliseconds.
static unsigned run_once(struct connection *connection,
                         const struct target *target, unsigned retry) {
  unsigned next_retry =
      retry * 2 < LONGEST_RETRY_MS ? retry * 2 : LONGEST_RETRY_MS;

  enum watch_result watch = WATCH_FAILED;
  if (get_identity(connection, target)) watch = watch_game(connection, target);
  if (watch == WATCH_INACTIVE) {
    publish(connection, CONNECTION_INACTIVE_LINK, NULL);
    return INACTIVE_RETRY_MS;
  }

  CURL *curl = NULL;
  struct websocket *socket = NULL;
  if (watch == WATCH_OK) curl = new_request(connection, target->host, NULL);
  if (curl != NULL) socket = open_socket(connection, target, curl);

  bool worked = false;
  if (socket != NULL) {
    blog(LOG_INFO, "[raw-poker] connected");
    feed_reset(&connection->feed);
    // We may have missed something, so don't compare with the old game.
    memset(&connection->last_game, 0, sizeof connection->last_game);
    worked = read_messages(connection, socket);
    websocket_close(socket);
    blog(LOG_INFO, "[raw-poker] disconnected");
  } else if (!interrupted(connection)) {
    blog(LOG_INFO, "[raw-poker] can't connect, trying again");
    publish(connection, CONNECTION_CONNECTING, NULL);
  }
  if (curl != NULL) curl_easy_cleanup(curl);
  return worked ? FIRST_RETRY_MS : next_retry;
}

static void *run(void *data) {
  struct connection *connection = data;
  os_set_thread_name("raw-poker connection");

  while (true) {
    // Take a copy of the link, so we don't hold the mutex while we work.
    char link[LINK_SIZE];
    pthread_mutex_lock(&connection->mutex);
    bool stopping = connection->stopping;
    connection->current_link = connection->link_number;
    snprintf(link, sizeof link, "%s", connection->link);
    pthread_mutex_unlock(&connection->mutex);
    if (stopping) break;

    struct target target;
    if (!link_parse(link, &target)) {
      publish(connection,
              link[0] == '\0' ? CONNECTION_NO_LINK : CONNECTION_BAD_LINK, NULL);
      os_event_wait(connection->wake);
      continue;
    }

    // While someone types a link, it changes with every letter. Wait for a
    // pause before we use it.
    publish(connection, CONNECTION_CONNECTING, NULL);
    unsigned wait = 300;
    unsigned retry = FIRST_RETRY_MS;
    connection->identity[0] = '\0';
    while (!interrupted(connection)) {
      os_event_timedwait(connection->wake, wait);
      if (interrupted(connection)) break;
      wait = retry = run_once(connection, &target, retry);
    }
  }
  return NULL;
}

// --- Called by the table -----------------------------------------------------

struct connection *connection_create(void) {
  struct connection *connection = bzalloc(sizeof(struct connection));
  pthread_mutex_init(&connection->mutex, NULL);
  os_event_init(&connection->wake, OS_EVENT_TYPE_AUTO);
  connection->revision = 1;
  connection->has_thread =
      pthread_create(&connection->thread, NULL, run, connection) == 0;
  if (!connection->has_thread) {
    blog(LOG_ERROR, "[raw-poker] can't start the connection");
  }
  return connection;
}

void connection_destroy(struct connection *connection) {
  pthread_mutex_lock(&connection->mutex);
  connection->stopping = true;
  pthread_mutex_unlock(&connection->mutex);
  os_event_signal(connection->wake);

  // The thread uses this memory, so it has to be done before we free it.
  if (connection->has_thread) pthread_join(connection->thread, NULL);
  os_event_destroy(connection->wake);
  pthread_mutex_destroy(&connection->mutex);
  bfree(connection);
}

void connection_set_link(struct connection *connection, const char *link) {
  pthread_mutex_lock(&connection->mutex);
  bool changed = strcmp(connection->link, link) != 0;
  if (changed) {
    snprintf(connection->link, sizeof connection->link, "%s", link);
    connection->link_number++;
    // Let go of the old game now. The thread may take a moment to notice, and
    // until then we would show that game, or add its players to the scene.
    connection->status = CONNECTION_CONNECTING;
    memset(&connection->game, 0, sizeof connection->game);
    connection->revision++;
  }
  pthread_mutex_unlock(&connection->mutex);
  if (changed) os_event_signal(connection->wake);
}

bool connection_poll(struct connection *connection, unsigned *seen,
                     enum connection_status *status, struct game *game) {
  pthread_mutex_lock(&connection->mutex);
  bool is_new = connection->revision != *seen;
  if (is_new) {
    *seen = connection->revision;
    *status = connection->status;
    *game = connection->game;
  }
  pthread_mutex_unlock(&connection->mutex);
  return is_new;
}
