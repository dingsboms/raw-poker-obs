#include "naming.h"

#include <stdio.h>
#include <string.h>

#define NAME_SIZE 300

// Names have to be different in OBS. Their webcam may already be "Mia".
static void find_free_name(char *free_name, const char *name) {
  snprintf(free_name, NAME_SIZE, "%s", name);
  for (int number = 2; number < 100; number++) {
    obs_source_t *taken = obs_get_source_by_name(free_name);
    if (taken == NULL) return;
    obs_source_release(taken);
    snprintf(free_name, NAME_SIZE, "%s %d", name, number);
  }
}

// We save two names: who it's for, and what we called it. If the source has
// another name than the last one, the streamer has changed it.
static void remember(obs_data_t *settings, const char *name,
                     const char *given_name) {
  obs_data_set_string(settings, "player_name", name);
  obs_data_set_string(settings, "given_name", given_name);
}

obs_source_t *naming_create(const char *id, const char *name,
                            obs_data_t *settings) {
  char free_name[NAME_SIZE];
  find_free_name(free_name, name);
  remember(settings, name, free_name);
  return obs_source_create(id, free_name, settings, NULL);
}

void naming_replace_default(obs_source_t *source, const char *name) {
  const char *suggested = obs_source_get_display_name(obs_source_get_id(source));
  const char *now = obs_source_get_name(source);
  size_t length = strlen(suggested);
  if (strncmp(now, suggested, length) != 0) return;
  // The rest may only be a number.
  if (now[length + strspn(now + length, " 0123456789")] != '\0') return;

  char free_name[NAME_SIZE];
  find_free_name(free_name, name);
  obs_source_set_name(source, free_name);
}

void naming_follow(obs_source_t *source, const char *name) {
  obs_data_t *settings = obs_source_get_settings(source);
  const char *given_name = obs_data_get_string(settings, "given_name");
  bool is_ours = strcmp(given_name, obs_source_get_name(source)) == 0;
  bool is_same = strcmp(obs_data_get_string(settings, "player_name"), name) == 0;
  if (is_ours && !is_same) {
    char free_name[NAME_SIZE];
    find_free_name(free_name, name);
    obs_source_set_name(source, free_name);
    remember(settings, name, free_name);
  }
  obs_data_release(settings);
}
