#include "websocket.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <util/bmem.h>
#include <util/dstr.h>
#include <util/platform.h>

// The two things that Windows does its own way.
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#define poll WSAPoll
static void random_bytes(void *bytes, size_t size) {
  BCryptGenRandom(NULL, bytes, (ULONG)size, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
}
#else
#include <poll.h>
static void random_bytes(void *bytes, size_t size) {
  arc4random_buf(bytes, size);
}
#endif

#define MESSAGE_SIZE_MAX (4 * 1024 * 1024)
#define ANSWER_SIZE_MAX (16 * 1024)
#define PATIENCE_NS (10 * 1000000000ULL) // 10 seconds

struct websocket {
  CURL *curl;
  bool (*should_stop)(void *);
  void *user;

  uint8_t *bytes; // what has arrived but we haven't handled yet
  size_t size;
  size_t capacity;
  struct dstr message; // OBS's growing string
  bool is_message_done;
};

// Sleeps until we can read (or write), but at most a quarter of a second.
static void wait_for(struct websocket *socket, short events) {
  curl_socket_t handle = CURL_SOCKET_BAD;
  curl_easy_getinfo(socket->curl, CURLINFO_ACTIVESOCKET, &handle);
  struct pollfd waiting = {.fd = handle, .events = events};
  poll(&waiting, 1, 250);
}

static bool send_all(struct websocket *socket, const uint8_t *bytes,
                     size_t size) {
  uint64_t deadline = os_gettime_ns() + PATIENCE_NS;
  while (size > 0) {
    size_t sent = 0;
    CURLcode code = curl_easy_send(socket->curl, bytes, size, &sent);
    if (code != CURLE_OK && code != CURLE_AGAIN) return false;
    bytes += sent;
    size -= sent;
    if (code == CURLE_AGAIN) {
      if (socket->should_stop(socket->user)) return false;
      if (os_gettime_ns() > deadline) return false;
      wait_for(socket, POLLOUT);
    }
  }
  return true;
}

static bool send_frame(struct websocket *socket, int kind,
                       const uint8_t *content, size_t length) {
  uint8_t mask[4];
  random_bytes(mask, sizeof mask);
  uint8_t *frame = bmalloc(length + FRAME_HEADER_MAX);
  size_t size = frame_write(kind, content, length, mask, frame);
  bool is_sent = send_all(socket, frame, size);
  bfree(frame);
  return is_sent;
}

bool websocket_send(struct websocket *socket, const char *text) {
  return send_frame(socket, FRAME_TEXT, (const uint8_t *)text, strlen(text));
}

// Reads whatever is there. WEBSOCKET_MESSAGE means "something new".
static enum websocket_result receive(struct websocket *socket) {
  if (socket->capacity - socket->size < 16384) {
    socket->capacity = socket->capacity * 2 + 32768;
    socket->bytes = brealloc(socket->bytes, socket->capacity);
  }
  size_t length = 0;
  CURLcode code = curl_easy_recv(socket->curl, socket->bytes + socket->size,
                                 socket->capacity - socket->size, &length);
  if (code == CURLE_AGAIN) return WEBSOCKET_NOTHING;
  if (code != CURLE_OK || length == 0) return WEBSOCKET_CLOSED;
  socket->size += length;
  return WEBSOCKET_MESSAGE;
}

// Forgets the first bytes and moves the rest to the front.
static void drop_bytes(struct websocket *socket, size_t count) {
  socket->size -= count;
  memmove(socket->bytes, socket->bytes + count, socket->size);
}

// --- Opening -----------------------------------------------------------------

// 16 random bytes as text. The server wants to see one, and nothing more.
static void make_key(char key[25]) {
  static const char letters[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  uint8_t numbers[21];
  random_bytes(numbers, sizeof numbers);
  for (int i = 0; i < 21; i++) key[i] = letters[numbers[i] % 64];
  memcpy(key + 21, "A==", 4); // base64 for 16 bytes always ends like this
}

// It starts as a normal web request that asks to switch to a WebSocket.
static bool ask_to_switch(struct websocket *socket, const char *path,
                          const char *protocol, const char *token) {
  const char *url = NULL;
  curl_easy_getinfo(socket->curl, CURLINFO_EFFECTIVE_URL, &url);
  const char *host = url != NULL ? strstr(url, "://") : NULL;
  if (host == NULL) return false;
  host += 3;
  int host_length = (int)strcspn(host, "/");

  char key[25];
  make_key(key);
  struct dstr request = {0};
  dstr_printf(&request,
              "GET %s HTTP/1.1\r\n"
              "Host: %.*s\r\n"
              "Upgrade: websocket\r\n"
              "Connection: Upgrade\r\n"
              "Sec-WebSocket-Version: 13\r\n"
              "Sec-WebSocket-Key: %s\r\n"
              "Sec-WebSocket-Protocol: %s\r\n"
              "Authorization: Bearer %s\r\n"
              "\r\n",
              path, host_length, host, key, protocol, token);
  bool is_sent = send_all(socket, (const uint8_t *)request.array, request.len);
  dstr_free(&request);
  return is_sent;
}

// Where does the answer end? At the first empty line. Returns 0 if it hasn't.
static size_t find_end(const uint8_t *bytes, size_t size) {
  for (size_t i = 4; i <= size; i++) {
    if (memcmp(bytes + i - 4, "\r\n\r\n", 4) == 0) return i;
  }
  return 0;
}

// The answer should be 101, "Switching Protocols".
static bool read_answer(struct websocket *socket) {
  uint64_t deadline = os_gettime_ns() + PATIENCE_NS;
  size_t end = 0;
  while ((end = find_end(socket->bytes, socket->size)) == 0) {
    if (socket->size > ANSWER_SIZE_MAX || os_gettime_ns() > deadline ||
        socket->should_stop(socket->user)) {
      return false;
    }
    enum websocket_result result = receive(socket);
    if (result == WEBSOCKET_CLOSED) return false;
    if (result == WEBSOCKET_NOTHING) wait_for(socket, POLLIN);
  }
  bool is_switched = memcmp(socket->bytes, "HTTP/1.1 101", 12) == 0;
  drop_bytes(socket, end); // what's left is already WebSocket
  return is_switched;
}

struct websocket *websocket_open(CURL *curl, const char *path,
                                 const char *protocol, const char *token,
                                 bool (*should_stop)(void *), void *user) {
  // Only connect and encrypt. After that, the connection is ours. Version 1.1,
  // because newer versions of HTTP can't switch like this.
  curl_easy_setopt(curl, CURLOPT_CONNECT_ONLY, 1L);
  curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
  if (curl_easy_perform(curl) != CURLE_OK) return NULL;

  struct websocket *socket = bzalloc(sizeof(struct websocket));
  socket->curl = curl;
  socket->should_stop = should_stop;
  socket->user = user;
  if (!ask_to_switch(socket, path, protocol, token) || !read_answer(socket)) {
    websocket_close(socket);
    return NULL;
  }
  return socket;
}

void websocket_close(struct websocket *socket) {
  dstr_free(&socket->message);
  bfree(socket->bytes);
  bfree(socket);
}

// --- Reading -----------------------------------------------------------------

// Returns false if the connection is over.
static bool handle_frame(struct websocket *socket, const struct frame *frame) {
  const uint8_t *content = socket->bytes + frame->start;
  switch (frame->kind) {
  case FRAME_CLOSE: return false;
  case FRAME_BINARY: return false; // we asked for text
  case FRAME_PONG: return true;
  case FRAME_PING:
    return send_frame(socket, FRAME_PONG, content, frame->length);
  default: break;
  }
  if (socket->message.len + frame->length > MESSAGE_SIZE_MAX) return false;
  dstr_ncat(&socket->message, (const char *)content, frame->length);
  socket->is_message_done = frame->is_last;
  return true;
}

enum websocket_result websocket_read(struct websocket *socket,
                                     const char **text) {
  if (socket->is_message_done) { // the one we returned last time
    dstr_resize(&socket->message, 0);
    socket->is_message_done = false;
  }
  while (true) {
    struct frame frame;
    enum frame_result found = frame_read(socket->bytes, socket->size, &frame);
    if (found == FRAME_BROKEN) return WEBSOCKET_CLOSED;
    if (found == FRAME_OK) {
      bool is_open = handle_frame(socket, &frame);
      drop_bytes(socket, frame.start + frame.length);
      if (!is_open) return WEBSOCKET_CLOSED;
      if (!socket->is_message_done) continue;
      *text = socket->message.array != NULL ? socket->message.array : "";
      return WEBSOCKET_MESSAGE;
    }

    enum websocket_result result = receive(socket);
    if (result == WEBSOCKET_CLOSED) return WEBSOCKET_CLOSED;
    if (result == WEBSOCKET_NOTHING) {
      wait_for(socket, POLLIN);
      return WEBSOCKET_NOTHING; // so that the caller can check if it should stop
    }
  }
}
