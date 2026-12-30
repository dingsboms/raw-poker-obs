#ifndef SHAPES_H
#define SHAPES_H

#include <stdbool.h>
#include <stdint.h>

#include "game.h"

// Shapes drawn by our own shader, shapes.effect. Colours are 0xAABBGGRR.

// Call these once, when the plugin starts and stops.
bool shapes_load(void);
void shapes_unload(void);

// A rectangle with rounded corners.
void box_draw(float x, float y, float width, float height, float radius,
              uint32_t color);

// The same, but the colour slides from one to another, top to bottom.
void box_draw_gradient(float x, float y, float width, float height,
                       float radius, uint32_t top, uint32_t bottom);

// Only the outline of a box. `line` is how thick it is.
void frame_draw(float x, float y, float width, float height, float radius,
                float line, uint32_t color);

// A poker chip seen from above. Make it lower than it's wide to see it from the
// side instead.
void chip_face_draw(float x, float y, float width, float height,
                    uint32_t color);

// A heart, diamond, club or spade in a square of this size.
void suit_draw(enum suit suit, float x, float y, float size, uint32_t color);

#endif
