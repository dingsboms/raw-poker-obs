#include "arrange.h"

#include <graphics/matrix4.h>
#include <math.h>
#include <string.h>

#include "live.h"
#include "naming.h"

#define SCENES_MAX 64

struct scene_list {
  obs_source_t *scenes[SCENES_MAX];
  int count;
};

static bool add_scene(void *data, obs_source_t *scene) {
  struct scene_list *list = data;
  if (list->count < SCENES_MAX) {
    list->scenes[list->count++] = obs_source_get_ref(scene);
  }
  return true; // keep going
}

static bool is_piece(obs_source_t *source, const char *game,
                     const struct place *place) {
  if (strcmp(obs_source_get_id(source), place->id) != 0) return false;
  obs_data_t *settings = obs_source_get_settings(source);
  bool is_same = strcmp(obs_data_get_string(settings, LIVE_ID), game) == 0;
  if (place->seat > 0 && obs_data_get_int(settings, "seat") != place->seat) {
    is_same = false;
  }
  obs_data_release(settings);
  return is_same;
}

struct search {
  const char *game;
  const struct place *place;
  obs_sceneitem_t *found;
};

static bool check_item(obs_scene_t *scene, obs_sceneitem_t *item, void *data) {
  UNUSED_PARAMETER(scene);
  struct search *search = data;
  if (!is_piece(obs_sceneitem_get_source(item), search->game, search->place)) return true;
  search->found = item;
  return false; // stop looking
}

// Looks at what it is and not at its name, because streamers rename things.
static obs_sceneitem_t *find_piece(obs_scene_t *scene, const char *game,
                                   const struct place *place) {
  struct search search = {.game = game, .place = place};
  obs_scene_enum_items(scene, check_item, &search);
  return search.found;
}

struct source_search {
  const char *game;
  const struct place *place;
  obs_source_t *found;
};

static bool check_source(void *data, obs_source_t *source) {
  struct source_search *search = data;
  if (obs_source_removed(source) || !is_piece(source, search->game, search->place)) {
    return true;
  }
  search->found = obs_source_get_ref(source);
  return search->found == NULL; // NULL means it's being removed, so look on
}

// Uses the piece from another scene, or makes a new one. Release it afterwards.
static obs_source_t *get_piece(const char *game, const struct place *place) {
  struct source_search search = {.game = game, .place = place};
  obs_enum_sources(check_source, &search);
  if (search.found != NULL) return search.found;

  obs_data_t *settings = obs_data_create();
  obs_data_set_string(settings, LIVE_ID, game);
  if (place->seat > 0) obs_data_set_int(settings, "seat", place->seat);
  obs_source_t *source = naming_create(place->id, place->name, settings);
  obs_data_release(settings);
  return source;
}

// Where does this point on the table end up in the scene?
static struct vec3 on_scene(const struct matrix4 *transform, float x, float y) {
  struct vec3 point;
  vec3_set(&point, x, y, 0);
  vec3_transform(&point, &point, transform);
  return point;
}

static void arrange_scene(obs_scene_t *scene, obs_sceneitem_t *table,
                          const char *game, const struct place *places,
                          int count, bool move_table, float table_x, float table_y) {
  // The table may be moved, resized and rotated. OBS has all of that in one
  // matrix, so we can use it to work out the same for each piece.
  struct matrix4 transform;
  obs_sceneitem_get_draw_transform(table, &transform);
  struct vec3 origin = on_scene(&transform, 0, 0);
  struct vec3 right = on_scene(&transform, 1, 0);
  struct vec3 down = on_scene(&transform, 0, 1);
  struct vec2 scale = {
      .x = hypotf(right.x - origin.x, right.y - origin.y),
      .y = hypotf(down.x - origin.x, down.y - origin.y),
  };

  for (int i = 0; i < count; i++) {
    const struct place *place = &places[i];
    if (!place->is_wanted) continue;
    obs_sceneitem_t *item = find_piece(scene, game, place);
    if (item != NULL) {
      obs_sceneitem_set_visible(item, true);
      continue;
    }

    obs_source_t *source = get_piece(game, place);
    if (source == NULL) continue;
    item = obs_scene_add(scene, source);
    obs_source_release(source); // the scene keeps it now
    if (item == NULL) continue;
    struct vec3 corner = on_scene(&transform, place->x, place->y);
    struct vec2 position = {.x = corner.x, .y = corner.y};
    obs_sceneitem_set_pos(item, &position);
    obs_sceneitem_set_scale(item, &scale);
    obs_sceneitem_set_rot(item, obs_sceneitem_get_rot(table));
  }
  if (move_table) {
    struct vec3 corner = on_scene(&transform, table_x, table_y);
    struct vec2 position = {.x = corner.x, .y = corner.y};
    // The size we just worked out is only right without these two.
    obs_sceneitem_set_bounds_type(table, OBS_BOUNDS_NONE);
    obs_sceneitem_set_alignment(table, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
    obs_sceneitem_set_scale(table, &scale);
    obs_sceneitem_set_pos(table, &position);
  }
}

bool arrange_pieces(obs_source_t *table, const char *game,
                    const struct place *places, int count, bool move_table,
                    float x, float y) {
  // First make a list, then change the scenes. Changing something while OBS is
  // going through it is asking for trouble.
  struct scene_list list = {0};
  obs_enum_scenes(add_scene, &list);

  bool is_found = false;
  for (int i = 0; i < list.count; i++) {
    obs_scene_t *scene = obs_scene_from_source(list.scenes[i]);
    obs_sceneitem_t *item =
        obs_scene_find_source(scene, obs_source_get_name(table));
    if (item != NULL) {
      arrange_scene(scene, item, game, places, count, move_table, x, y);
      is_found = true;
    }
    obs_source_release(list.scenes[i]);
  }
  return is_found;
}
