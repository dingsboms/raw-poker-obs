#ifndef WEBSOCKET_H
#define WEBSOCKET_H

#include <curl/curl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// A WebSocket: a connection that stays open, where both sides can send messages
// at any time. The rules are in RFC 6455.
//
// libcurl can do this by itself, but not the version that older Macs have. So
// curl opens the encrypted connection, and we do the rest.

struct websocket;

// `curl` has the server's address, starting with http:// or https://. Gives up
// if `should_stop` returns true. Returns NULL if it doesn't work.
struct websocket *websocket_open(CURL *curl, const char *path,
                                 const char *protocol, const char *token,
                                 bool (*should_stop)(void *), void *user);
void websocket_close(struct websocket *socket); // but not the curl handle

bool websocket_send(struct websocket *socket, const char *text);

enum websocket_result { WEBSOCKET_NOTHING, WEBSOCKET_MESSAGE, WEBSOCKET_CLOSED };

// Waits a moment for a message. The text belongs to the socket, and is there
// until the next call.
enum websocket_result websocket_read(struct websocket *socket,
                                     const char **text);

// --- The parts that need no network, here so that tests.c can use them -------

// Messages travel in frames: a few bytes about the content, then the content.
enum frame_kind {
  FRAME_MORE = 0, // the message continues
  FRAME_TEXT = 1,
  FRAME_BINARY = 2,
  FRAME_CLOSE = 8,
  FRAME_PING = 9, // "are you there?"
  FRAME_PONG = 10,
};

struct frame {
  bool is_last; // of its message
  int kind;
  size_t start; // where the content starts
  size_t length;
};

enum frame_result { FRAME_OK, FRAME_INCOMPLETE, FRAME_BROKEN };

// Reads the frame at the start of `bytes`, which come from the server.
enum frame_result frame_read(const uint8_t *bytes, size_t size,
                             struct frame *frame);

#define FRAME_HEADER_MAX 14

// Writes a whole frame to `out`, which needs room for the content and
// FRAME_HEADER_MAX more. Returns its size.
size_t frame_write(int kind, const uint8_t *content, size_t length,
                   const uint8_t mask[4], uint8_t *out);

#endif
