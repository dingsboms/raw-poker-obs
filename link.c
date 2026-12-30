#include "link.h"

#include <curl/curl.h>
#include <stdio.h>
#include <string.h>

#define REAL_HOST "https://maincloud.spacetimedb.com"
#define REAL_DATABASE "raw-poker"

// Finds `name` in "...?a=1&b=2" and copies its value, with %3A and such turned
// back into normal characters. Returns false if it's missing or too long.
static bool get_param(const char *link, const char *name, char *value,
                      size_t max) {
  size_t name_length = strlen(name);
  const char *at = strchr(link, '?');
  while (at != NULL) {
    at++; // skip the ? or &
    if (strncmp(at, name, name_length) == 0 && at[name_length] == '=') {
      at += name_length + 1;
      int raw_length = (int)strcspn(at, "&# \t\r\n");
      if (raw_length == 0) return false; // curl reads 0 as "all of it"
      int length = 0;
      char *plain = curl_easy_unescape(NULL, at, raw_length, &length);
      if (plain == NULL) return false;
      bool fits = (size_t)length < max && strlen(plain) == (size_t)length;
      if (fits) snprintf(value, max, "%s", plain);
      curl_free(plain);
      return fits;
    }
    at = strchr(at, '&');
  }
  return false;
}

// Copies a key that is pasted on its own, without any spaces around it.
static bool get_key(const char *text, char *key, size_t max) {
  text += strspn(text, " \t\r\n");
  size_t length = strcspn(text, " \t\r\n");
  const char *rest = text + length;
  if (length >= max || rest[strspn(rest, " \t\r\n")] != '\0') return false;
  memcpy(key, text, length);
  key[length] = '\0';
  return true;
}

static bool is_url_safe(const char *text) {
  return text[strspn(text, "abcdefghijklmnopqrstuvwxyz"
                           "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")] == '\0';
}

bool link_parse(const char *link, struct target *target) {
  struct target next = {.host = REAL_HOST, .database = REAL_DATABASE};

  bool is_link = strchr(link, '?') != NULL;
  if (is_link ? !get_param(link, "t", next.token, sizeof next.token)
              : !get_key(link, next.token, sizeof next.token)) {
    return false;
  }
  // The same rule as on the server.
  if (strlen(next.token) < 22 || !is_url_safe(next.token)) return false;

  // Only test links have these two, so it's fine if they're missing.
  get_param(link, "host", next.host, sizeof next.host);
  get_param(link, "db", next.database, sizeof next.database);
  if (strncmp(next.host, "https://", 8) != 0 &&
      strncmp(next.host, "http://", 7) != 0) {
    return false;
  }
  if (strpbrk(next.host, "?#@ \r\n") != NULL) return false;
  if (!is_url_safe(next.database)) return false;

  size_t length = strlen(next.host);
  if (next.host[length - 1] == '/') next.host[length - 1] = '\0';

  *target = next;
  return true;
}

void link_shorten(char *link) {
  struct target target;
  if (!link_parse(link, &target)) return;
  if (strcmp(target.host, REAL_HOST) != 0) return;
  if (strcmp(target.database, REAL_DATABASE) != 0) return;
  strcpy(link, target.token); // always fits: the key came from this text
}
