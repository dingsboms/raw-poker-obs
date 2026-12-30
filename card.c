#include "card.h"

#include "shapes.h"
#include "text.h"

// Colours are backwards: 0xAABBGGRR (opacity, blue, green, red).
#define WHITE 0xFFFFFFFF
#define PAPER 0xFFF4F0EE // almost white, for the bottom of the card
#define EDGE 0x40000000  // see-through black
#define BLACK 0xFF1A1A1A
#define RED 0xFF2F2FDC
#define INDIGO 0xFF9F3F30
#define DARK_INDIGO 0xFF7E231A
#define FAINT_WHITE 0xB3FFFFFF
#define SLOT 0x40000000
#define SLOT_FRAME 0x66FFFFFF

// Everything one card needs to remember. Each card in a scene gets its own.
struct card {
  uint32_t width;
  uint32_t height;
  struct playing_card value;
  obs_source_t *rank; // OBS's own text source, which draws "A" for us
};

static const char *card_name(void *type_data) {
  UNUSED_PARAMETER(type_data);
  return "Raw Poker Card";
}

static const char *rank_name(int rank) {
  static const char *names[] = {"?", "?", "2", "3",  "4", "5", "6", "7",
                                "8", "9", "10", "J", "Q", "K", "A"};
  if (rank < 2 || rank > 14) return "?"; // never read outside the array
  return names[rank];
}

static uint32_t suit_color(enum suit suit) {
  return suit == SUIT_HEARTS || suit == SUIT_DIAMONDS ? RED : BLACK;
}

// Somebody changed the settings: copy them into our card.
static void card_update(void *data, obs_data_t *settings) {
  struct card *card = data;
  card->value.rank = (int)obs_data_get_int(settings, "rank");
  card->value.suit = (enum suit)obs_data_get_int(settings, "suit");
  text_set(card->rank, rank_name(card->value.rank),
           suit_color(card->value.suit));
}

// A card was added: reserve memory for it. OBS keeps the pointer we return and
// hands it back as `data` in every function below.
static void *card_create(obs_data_t *settings, obs_source_t *source) {
  UNUSED_PARAMETER(source);
  struct card *card = bzalloc(sizeof(struct card));
  card->width = (uint32_t)obs_data_get_int(settings, "width");
  card->height = (uint32_t)obs_data_get_int(settings, "height");
  card->rank = text_create((int)card->width);
  card_update(card, settings);
  return card;
}

// The card was removed: give the memory back.
static void card_destroy(void *data) {
  struct card *card = data;
  obs_source_release(card->rank);
  bfree(card);
}

static uint32_t card_width(void *data) {
  struct card *card = data;
  return card->width;
}

static uint32_t card_height(void *data) {
  struct card *card = data;
  return card->height;
}

static void draw_back(float width, float height) {
  float radius = width * 0.14f;
  box_draw_gradient(0, 0, width, height, radius, INDIGO, DARK_INDIGO);

  // A thin line inside. It's a light box with a slightly smaller one on top,
  // which needs the same colours as the card has right there.
  float gap = width * 0.13f;
  float line = width * 0.02f;
  box_draw(gap, gap, width - 2 * gap, height - 2 * gap, radius * 0.6f,
           FAINT_WHITE);
  gap += line;
  box_draw_gradient(gap, gap, width - 2 * gap, height - 2 * gap,
                    radius * 0.6f - line, INDIGO, DARK_INDIGO);
  float size = width * 0.36f;
  suit_draw(SUIT_SPADES, (width - size) / 2, (height - size) / 2, size,
            FAINT_WHITE);
}

// Called for every frame, e.g. 60 times a second. All sizes are parts of the
// card's width, so that small and big cards look the same.
static void card_render(void *data, gs_effect_t *unused) {
  UNUSED_PARAMETER(unused);
  struct card *card = data;
  float width = (float)card->width;
  float height = (float)card->height;
  if (card->value.suit == SUIT_UNKNOWN) {
    draw_back(width, height);
    return;
  }

  // The same look as Raw Poker has on a TV: one big rank and one big suit.
  float radius = width * 0.14f;
  float edge = width * 0.008f;
  box_draw(0, 0, width, height, radius, EDGE);
  box_draw_gradient(edge, edge, width - 2 * edge, height - 2 * edge,
                    radius - edge, WHITE, PAPER);
  text_draw(card->rank, width * 0.08f, width * -0.02f, width * 0.84f,
            width * 0.68f, ALIGN_LEFT);
  float size = width * 0.54f;
  suit_draw(card->value.suit, width * 0.92f - size,
            height - width * 0.09f - size, size, suit_color(card->value.suit));
}

// The form we hand to OBS: what this source is, and which function to call when.
// Not static, because plugin.c needs it.
struct obs_source_info card_info = {
    .id = "raw_poker_card",
    .type = OBS_SOURCE_TYPE_INPUT,
    // CAP_DISABLED keeps it out of the + menu.
    .output_flags =
        OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_CAP_DISABLED,
    .get_name = card_name,
    .create = card_create,
    .destroy = card_destroy,
    .update = card_update,
    .get_width = card_width,
    .get_height = card_height,
    .video_render = card_render,
};

obs_source_t *card_new(int width, int height) {
  // Each card needs its own settings. OBS keeps a pointer to them, not a copy,
  // so cards sharing one object would all show the same rank and suit.
  obs_data_t *settings = obs_data_create();
  obs_data_set_int(settings, "width", width);
  obs_data_set_int(settings, "height", height);
  obs_source_t *card =
      obs_source_create_private("raw_poker_card", "poker card", settings);
  obs_data_release(settings);
  return card;
}

void card_slot_draw(float x, float y, float width, float height) {
  float radius = width * 0.14f; // the same corners as a card has
  box_draw(x, y, width, height, radius, SLOT);
  frame_draw(x, y, width, height, radius, width * 0.016f, SLOT_FRAME);
}

void card_show(obs_source_t *card, struct playing_card value) {
  obs_data_t *settings = obs_data_create();
  obs_data_set_int(settings, "rank", value.rank);
  obs_data_set_int(settings, "suit", (int)value.suit);
  obs_source_update(card, settings);
  obs_data_release(settings);
}
