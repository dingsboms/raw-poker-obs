#include <string.h>

#include "websocket.h"

#define FRAME_LENGTH_MAX (4 * 1024 * 1024)

// The first byte is 1 bit for "last", 3 unused bits and 4 bits for the kind.
// The second is 1 bit for "masked" and 7 bits for the length. If the length is
// 126 or 127, the real one is in the next 2 or 8 bytes.
enum frame_result frame_read(const uint8_t *bytes, size_t size,
                             struct frame *frame) {
  if (size < 2) return FRAME_INCOMPLETE;
  if ((bytes[0] & 0x70) != 0) return FRAME_BROKEN; // unused bits
  if ((bytes[1] & 0x80) != 0) return FRAME_BROKEN; // servers never mask

  uint64_t length = bytes[1] & 0x7F;
  size_t length_bytes = length == 126 ? 2 : length == 127 ? 8 : 0;
  if (size < 2 + length_bytes) return FRAME_INCOMPLETE;
  if (length_bytes > 0) {
    length = 0;
    // Biggest part first: each byte moves the ones before it up by 8 bits.
    for (size_t i = 0; i < length_bytes; i++) {
      length = length << 8 | bytes[2 + i];
    }
  }
  if (length > FRAME_LENGTH_MAX) return FRAME_BROKEN;

  frame->is_last = (bytes[0] & 0x80) != 0;
  frame->kind = bytes[0] & 0x0F;
  frame->start = 2 + length_bytes;
  frame->length = (size_t)length;
  switch (frame->kind) {
  case FRAME_MORE:
  case FRAME_TEXT:
  case FRAME_BINARY: break;
  case FRAME_CLOSE:
  case FRAME_PING:
  case FRAME_PONG: // these are always small and in one piece
    if (!frame->is_last || length > 125) return FRAME_BROKEN;
    break;
  default: return FRAME_BROKEN;
  }
  return size - frame->start >= length ? FRAME_OK : FRAME_INCOMPLETE;
}

size_t frame_write(int kind, const uint8_t *content, size_t length,
                   const uint8_t mask[4], uint8_t *out) {
  size_t at = 0;
  out[at++] = (uint8_t)(0x80 | kind);
  if (length < 126) {
    out[at++] = (uint8_t)(0x80 | length);
  } else {
    int length_bytes = length <= 0xFFFF ? 2 : 8;
    out[at++] = (uint8_t)(0x80 | (length_bytes == 2 ? 126 : 127));
    for (int i = length_bytes - 1; i >= 0; i--) {
      out[at++] = (uint8_t)((uint64_t)length >> (8 * i));
    }
  }

  // Clients have to scramble what they send. It hides nothing, because the key
  // comes along, but it keeps old network equipment from misreading it.
  memcpy(out + at, mask, 4);
  at += 4;
  for (size_t i = 0; i < length; i++) out[at++] = content[i] ^ mask[i % 4];
  return at;
}
