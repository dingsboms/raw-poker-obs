#include "chips.h"

#include "shapes.h"

#define STACKS_MAX 4  // more than this would push the text away
#define STACK_HIGHEST 8
#define CHIP_THICKNESS 9
#define STACK_GAP 6
#define NO_CHIPS 0x59B0B0B0 // see-through grey

struct kind {
  uint32_t value;
  uint32_t color; // 0xAABBGGRR
};

// The most valuable first. The colours are the ones casinos often use.
static const struct kind kinds[] = {
    {5000, 0xFF2A8AE0}, // orange
    {1000, 0xFF35B5E0}, // yellow
    {500, 0xFFA8407A},  // purple
    {100, 0xFF2B2B2B},  // black
    {25, 0xFF4E8F2C},   // green
    {5, 0xFF2F2FC8},    // red
    {1, 0xFFB0703A},    // blue
};
#define KIND_COUNT (int)(sizeof kinds / sizeof kinds[0])

// Pays the amount with as few chips as possible. Returns how many stacks that
// makes. Small change is left out if there are too many.
static int count_stacks(uint32_t amount, int kind_of[STACKS_MAX],
                        uint32_t height_of[STACKS_MAX]) {
  int stacks = 0;
  for (int i = 0; i < KIND_COUNT && stacks < STACKS_MAX; i++) {
    uint32_t count = amount / kinds[i].value;
    amount %= kinds[i].value;
    if (count == 0) continue;
    kind_of[stacks] = i;
    height_of[stacks] = count < STACK_HIGHEST ? count : STACK_HIGHEST;
    stacks++;
  }
  return stacks;
}

// The same colour, but darker. For the side of a chip.
static uint32_t darker(uint32_t color) {
  return 0xFF000000 | ((color >> 1) & 0x7F7F7F); // half of each part
}

void chip_draw(uint32_t amount, float x, float y, float size) {
  int kind = KIND_COUNT - 1;
  for (int i = KIND_COUNT - 1; i >= 0; i--) {
    if (amount >= kinds[i].value) kind = i;
  }
  chip_face_draw(x, y, size, size, kinds[kind].color);
}

float stacks_width(uint32_t amount) {
  int kind_of[STACKS_MAX];
  uint32_t height_of[STACKS_MAX];
  int stacks = count_stacks(amount, kind_of, height_of);
  if (stacks == 0) stacks = 1; // the faint one
  return (float)(stacks * STACK_WIDTH + (stacks - 1) * STACK_GAP);
}

void stacks_draw(uint32_t amount, float x, float bottom) {
  int kind_of[STACKS_MAX];
  uint32_t height_of[STACKS_MAX];
  int stacks = count_stacks(amount, kind_of, height_of);

  float face = STACK_WIDTH * 0.5f; // seen from the side, a circle looks flat
  if (stacks == 0) {
    chip_face_draw(x, bottom - face - CHIP_THICKNESS, STACK_WIDTH, face,
                   NO_CHIPS);
  }
  for (int i = 0; i < stacks; i++) {
    uint32_t color = kinds[kind_of[i]].color;
    // From the bottom up, so that each chip covers the one below it.
    for (uint32_t c = 0; c < height_of[i]; c++) {
      float y = bottom - face - CHIP_THICKNESS * (float)(c + 1);
      chip_face_draw(x, y + CHIP_THICKNESS - 1, STACK_WIDTH, face,
                     darker(color));
      chip_face_draw(x, y, STACK_WIDTH, face, color);
    }
    x += STACK_WIDTH + STACK_GAP;
  }
}
