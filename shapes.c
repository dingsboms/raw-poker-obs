#include "shapes.h"

#include <obs-module.h>

static gs_effect_t *shapes; // the shader, shared by everything we draw

bool shapes_load(void) {
  char *path = obs_module_file("shapes.effect");
  char *error = NULL;
  obs_enter_graphics(); // only one thread may use the graphics card at a time
  if (path != NULL) shapes = gs_effect_create_from_file(path, &error);
  obs_leave_graphics();
  if (shapes == NULL) {
    blog(LOG_ERROR, "[raw-poker] can't load shapes.effect: %s",
         error != NULL ? error : "file not found");
  }
  bfree(error);
  bfree(path);
  return shapes != NULL;
}

void shapes_unload(void) {
  obs_enter_graphics();
  gs_effect_destroy(shapes);
  shapes = NULL;
  obs_leave_graphics();
}

static gs_eparam_t *find(const char *name) {
  return gs_effect_get_param_by_name(shapes, name);
}

static void set_color(const char *name, uint32_t color) {
  struct vec4 parts; // the graphics card wants four decimals from 0 to 1
  vec4_from_rgba(&parts, color);
  gs_effect_set_vec4(find(name), &parts);
}

// Runs the shader for every pixel of this rectangle.
static void run(const char *technique, float x, float y, float width,
                float height) {
  gs_matrix_push();
  gs_matrix_translate3f(x, y, 0);
  gs_matrix_scale3f(width, height, 1);
  while (gs_effect_loop(shapes, technique)) {
    gs_draw_sprite(NULL, 0, 1, 1); // 1 by 1, stretched by the line above
  }
  gs_matrix_pop();
}

void box_draw_gradient(float x, float y, float width, float height,
                       float radius, uint32_t top, uint32_t bottom) {
  if (width <= 0 || height <= 0) return;
  // Corners can't be rounder than a half circle.
  if (radius > width / 2) radius = width / 2;
  if (radius > height / 2) radius = height / 2;

  struct vec2 size = {.x = width, .y = height};
  gs_effect_set_vec2(find("size"), &size);
  gs_effect_set_float(find("radius"), radius);
  set_color("top_color", top);
  set_color("bottom_color", bottom);
  run("Box", x, y, width, height);
}

void box_draw(float x, float y, float width, float height, float radius,
              uint32_t color) {
  box_draw_gradient(x, y, width, height, radius, color, color);
}

void frame_draw(float x, float y, float width, float height, float radius,
                float line, uint32_t color) {
  struct vec2 size = {.x = width, .y = height};
  gs_effect_set_vec2(find("size"), &size);
  gs_effect_set_float(find("radius"), radius);
  gs_effect_set_float(find("frame_width"), line);
  set_color("top_color", color);
  run("Frame", x, y, width, height);
}

void chip_face_draw(float x, float y, float width, float height,
                    uint32_t color) {
  set_color("top_color", color);
  run("Chip", x, y, width, height);
}

void suit_draw(enum suit suit, float x, float y, float size, uint32_t color) {
  gs_effect_set_int(find("suit"), (int)suit);
  set_color("top_color", color);
  run("Suit", x, y, size, size);
}
