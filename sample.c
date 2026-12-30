#include "sample.h"

#include <obs-module.h>
#include <stdio.h>
#include <util/platform.h>

#include "decode.h"

// Reads a file that is packed inside the plugin. Returns 0 if it isn't there.
static size_t read_file(const char *name, const char *kind, uint8_t *bytes,
                        size_t max) {
  char relative[128];
  snprintf(relative, sizeof relative, "samples/%s.%s.pb", name, kind);

  char *path = obs_module_file(relative); // the full path, or NULL
  if (path == NULL) return 0;

  FILE *file = os_fopen(path, "rb");
  bfree(path);
  if (file == NULL) return 0;

  size_t size = fread(bytes, 1, max, file);
  fclose(file);
  return size;
}

bool sample_load(const char *name, struct game *game) {
  uint8_t bytes[4096];
  size_t size = read_file(name, "view", bytes, sizeof bytes);
  enum decode_result result = decode_game(bytes, size, game);
  if (result != DECODE_OK) {
    blog(LOG_WARNING, "[raw-poker] can't read the game '%s' (%s)", name,
         result == DECODE_TOO_NEW ? "the plugin needs an update" : "bad data");
    return false;
  }

  // In the lobby nobody has cards, so a missing file is fine.
  size = read_file(name, "cards", bytes, sizeof bytes);
  if (size > 0 && decode_hand(bytes, size, game) != DECODE_OK) {
    blog(LOG_WARNING, "[raw-poker] can't read the cards of '%s'", name);
  }

  // The samples have no win chances, so give everyone the same one.
  int playing = 0;
  for (int i = 0; i < game->player_count; i++) {
    if (!game->players[i].folded) playing++;
  }
  for (int i = 0; i < game->player_count; i++) {
    game->players[i].has_win_chance = true;
    game->players[i].win_chance = playing > 0 ? 1.0f / (float)playing : 0;
  }
  return true;
}
