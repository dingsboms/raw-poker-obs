#include "text.h"

obs_source_t *text_create(int size) {
  obs_data_t *font = obs_data_create();
  obs_data_set_string(font, "face", "Arial");
  obs_data_set_string(font, "style", "Bold");
  obs_data_set_int(font, "flags", OBS_FONT_BOLD); // Windows looks at this one
  obs_data_set_int(font, "size", size);

  obs_data_t *settings = obs_data_create();
  obs_data_set_obj(settings, "font", font);

  // Private: it never shows up in OBS's own lists.
  obs_source_t *text =
      obs_source_create_private("text_ft2_source_v2", "poker text", settings);

  obs_data_release(settings);
  obs_data_release(font);
  return text;
}

void text_set(obs_source_t *text, const char *words, uint32_t color) {
  obs_data_t *settings = obs_data_create();
  obs_data_set_string(settings, "text", words);
  obs_data_set_int(settings, "color1", color); // the text source can fade
  obs_data_set_int(settings, "color2", color); // between two colours
  obs_source_update(text, settings);
  obs_data_release(settings);
}

// The biggest scale at which it still fits in the box.
static float fit(float width, float height, float box_width, float box_height) {
  float scale = box_width / width;
  return scale < box_height / height ? scale : box_height / height;
}

float text_width(obs_source_t *text, float box_width, float box_height) {
  float width = (float)obs_source_get_width(text);
  float height = (float)obs_source_get_height(text);
  if (width == 0 || height == 0) return 0; // not ready yet
  return width * fit(width, height, box_width, box_height);
}

void text_draw(obs_source_t *text, float box_x, float box_y, float box_width,
               float box_height, enum align align) {
  float width = (float)obs_source_get_width(text);
  float height = (float)obs_source_get_height(text);
  if (width == 0 || height == 0) return; // not ready yet

  float scale = fit(width, height, box_width, box_height);

  float space = box_width - width * scale; // what's left over sideways
  float x = box_x;
  if (align == ALIGN_CENTER) x += space / 2;
  if (align == ALIGN_RIGHT) x += space;

  gs_matrix_push(); // remember the current position and scale...
  gs_matrix_translate3f(x, box_y + (box_height - height * scale) / 2, 0);
  gs_matrix_scale3f(scale, scale, 1);
  obs_source_video_render(text);
  gs_matrix_pop(); // ...and go back to it
}
