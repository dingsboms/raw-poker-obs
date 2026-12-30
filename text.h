#ifndef TEXT_H
#define TEXT_H

#include <obs-module.h>

// Text, drawn by OBS's own text source. Shared by the card and the table.

// Give it back with obs_source_release when you're done.
// `size` is the font size. Pick one close to how big it will be drawn.
obs_source_t *text_create(int size);

void text_set(obs_source_t *text, const char *words, uint32_t color);

// Draws the text as big as it can be inside a box.
enum align { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT };
void text_draw(obs_source_t *text, float box_x, float box_y, float box_width,
               float box_height, enum align align);

// How wide it gets in a box of this size. For placing something beside it.
float text_width(obs_source_t *text, float box_width, float box_height);

#endif
