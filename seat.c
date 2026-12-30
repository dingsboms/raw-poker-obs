#include "seat.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "card.h"
#include "chips.h"
#include "shapes.h"
#include "text.h"

#define CARD_WIDTH 70
#define CARD_HEIGHT 98
#define BORDER 4
#define PADDING 12
#define BAR_HEIGHT 8
#define RADIUS 12

// 0xAABBGGRR
#define PANEL 0xFF2B241E
#define GOLD 0xFF4EC1F2
#define WHITE 0xFFFFFFFF
#define FOLDED_SHADE 0xA62B241E // see-through PANEL
#define GREY 0xFF808080
#define GREEN 0xFF71B33C
#define BLACK 0xFF1A1A1A
#define SLATE 0xFF6E5A4A
#define DARK_GREY 0xFF45403C
#define DARK_GREEN 0xFF4C8A2A
#define ORANGE 0xFF1F78E0
#define RED 0xFF2F2FDC

#define ACTION_SECONDS 2.5f // how long to show an action at the very least
#define BURST_CHIPS 10
#define CHIP_SIZE 26

static const uint32_t kinds_for_burst[] = {5, 25, 100, 1}; // for the colours

void seat_create(struct seat *seat) {
  for (int i = 0; i < HAND_MAX; i++) {
    seat->cards[i] = card_new(CARD_WIDTH, CARD_HEIGHT);
  }
  seat->name = text_create(40);
  seat->chips = text_create(40);
  seat->chance = text_create(40);
  seat->banner_text = text_create(40);
}

void seat_destroy(struct seat *seat) {
  for (int i = 0; i < HAND_MAX; i++) {
    obs_source_release(seat->cards[i]);
  }
  obs_source_release(seat->name);
  obs_source_release(seat->chips);
  obs_source_release(seat->chance);
  obs_source_release(seat->banner_text);
}

static const char *kind_name(enum hand_kind kind) {
  switch (kind) {
  case HAND_UNKNOWN: return NULL;
  case HAND_HIGH_CARD: return "High card";
  case HAND_PAIR: return "Pair";
  case HAND_TWO_PAIR: return "Two pair";
  case HAND_THREE_OF_A_KIND: return "Three of a kind";
  case HAND_STRAIGHT: return "Straight";
  case HAND_FLUSH: return "Flush";
  case HAND_FULL_HOUSE: return "Full house";
  case HAND_FOUR_OF_A_KIND: return "Four of a kind";
  case HAND_STRAIGHT_FLUSH: return "Straight flush";
  }
  return NULL;
}

static void set_banner(struct seat *seat, const char *words, uint32_t text,
                       uint32_t background, uint32_t amount) {
  text_set(seat->banner_text, words, text);
  seat->banner_color = background;
  seat->banner_amount = amount;
}

static void set_action_banner(struct seat *seat, enum action action,
                              uint32_t amount) {
  char words[32];
  const char *name = "";
  uint32_t color = SLATE;
  switch (action) {
  case ACTION_NONE: return;
  case ACTION_BLIND: name = "Blind"; break;
  case ACTION_CHECK: name = "Check"; break;
  case ACTION_CALL: name = "Call"; color = DARK_GREEN; break;
  case ACTION_BET: name = "Bet"; color = ORANGE; break;
  case ACTION_RAISE: name = "Raise to"; color = ORANGE; break;
  case ACTION_ALL_IN: name = "All in"; color = RED; break;
  case ACTION_FOLD: name = "Fold"; color = DARK_GREY; break;
  }
  if (amount > 0) {
    snprintf(words, sizeof words, "%s %u", name, amount);
  } else {
    snprintf(words, sizeof words, "%s", name);
  }
  set_banner(seat, words, WHITE, color, amount);
}

static void set_chips_text(struct seat *seat) {
  char words[32];
  snprintf(words, sizeof words, "%u", counter_value(&seat->chip_counter));
  if (seat->is_folded) snprintf(words, sizeof words, "Folded");
  if (seat->is_out) snprintf(words, sizeof words, "Out");
  text_set(seat->chips, words,
           seat->is_folded ? GREY : GOLD);
}

void seat_show(struct seat *seat, const struct player *player,
               const struct game *game) {
  // Someone new in this seat? Then don't animate from the last one's chips.
  if (strcmp(seat->uid, player->uid) != 0) {
    snprintf(seat->uid, sizeof seat->uid, "%s", player->uid);
    counter_run(&seat->chip_counter, player->chips, player->chips, 0);
    seat->is_winner = false;
    seat->action_number = player->action_number;
    seat->action_age = ACTION_SECONDS;
    if (player->is_action_current) {
      set_action_banner(seat, player->action, player->action_amount);
    }
    seat->banner = 0;
    seat->shade = 0;
  }

  bool is_winner = player->prize > 0;
  if (is_winner && !seat->is_winner) {
    uint32_t before =
        player->chips > player->prize ? player->chips - player->prize : 0;
    counter_run(&seat->chip_counter, before, player->chips, WIN_SECONDS);
    seat->glow = 0;
  } else {
    counter_go_to(&seat->chip_counter, player->chips, BET_SECONDS);
  }

  // A winner's banner is more important than how they got there.
  if (player->action_number != seat->action_number) {
    seat->action_number = player->action_number;
    seat->action_age = 0;
    if (!is_winner) {
      set_action_banner(seat, player->action, player->action_amount);
    }
  }
  seat->is_action_current =
      player->is_action_current && player->action != ACTION_NONE;

  seat->is_winner = is_winner;
  // Someone who is out is grey already. Darker would be hard to read.
  seat->is_loser = game->is_over && !is_winner && !player->is_out;
  seat->is_turn = player->is_turn;
  seat->is_folded = player->folded;
  seat->is_out = player->is_out;
  // Folded players keep their cards, greyed out. Someone who wasn't dealt in
  // also counts as folded, but then we don't know any cards.
  seat->has_cards = game->in_hand &&
                    (!player->folded || player->hand[0].suit != SUIT_UNKNOWN);
  // Once there's a winner, chances only confuse.
  seat->has_chance =
      seat->has_cards && !player->folded && player->has_win_chance &&
      !game->is_over;
  seat->win_chance = player->win_chance;
  for (int i = 0; i < HAND_MAX; i++) {
    card_show(seat->cards[i], player->hand[i]);
  }

  text_set(seat->name, player->name, player->folded ? GREY : WHITE);
  set_chips_text(seat);

  char words[64];
  if (is_winner) {
    snprintf(words, sizeof words, "+%u", player->prize);
    text_set(seat->chance, words, GREEN);
    const char *kind = kind_name(player->won_with);
    snprintf(words, sizeof words, "Winner%s%s", kind != NULL ? " - " : "",
             kind != NULL ? kind : "");
    set_banner(seat, words, BLACK, GOLD, 0);
  } else if (seat->has_chance) {
    snprintf(words, sizeof words, "%.0f%%", player->win_chance * 100);
    text_set(seat->chance, words, WHITE);
  }
}

void seat_tick(struct seat *seat, float seconds) {
  if (counter_tick(&seat->chip_counter, seconds)) set_chips_text(seat);
  // Actions stay out until it's that player's turn again, or the next street.
  bool shows_action =
      seat->action_age < ACTION_SECONDS ||
      (seat->is_action_current && !seat->is_turn && !seat->is_folded);
  if (seat->is_loser && seat->action_age >= ACTION_SECONDS) {
    shows_action = false;
  }
  seat->action_age += seconds;
  seat->banner = move_towards(seat->banner, seat->is_winner || shows_action,
                              seconds, 0.3f);
  seat->shade = move_towards(seat->shade, seat->is_loser, seconds, 0.5f);
  seat->glow += seconds;
}

// Mixes two colours. 0 gives the first one, and 1 gives the second.
static uint32_t mix(uint32_t first, uint32_t second, float amount) {
  uint32_t mixed = 0;
  for (int shift = 0; shift < 32; shift += 8) { // one byte for each part
    float a = (float)((first >> shift) & 0xFF);
    float b = (float)((second >> shift) & 0xFF);
    mixed |= (uint32_t)(a + (b - a) * amount) << shift;
  }
  return mixed;
}

static void draw_banner_words(struct seat *seat, float x, float y) {
  float chip = seat->banner_amount > 0 ? 28 : 0;
  float gap = chip > 0 ? 8 : 0;
  float height = SEAT_BANNER_HEIGHT - 8;
  float width = text_width(seat->banner_text,
                           SEAT_WIDTH - 2 * PADDING - chip - gap, height);
  float left = x + (SEAT_WIDTH - chip - gap - width) / 2;
  if (chip > 0) {
    chip_draw(seat->banner_amount, left, y + (SEAT_BANNER_HEIGHT - chip) / 2,
              chip);
  }
  text_draw(seat->banner_text, left + chip + gap, y + 1, width, height,
            ALIGN_LEFT);
}

// The winner's chips fall into the box, one after another.
static void draw_burst(struct seat *seat, float x, float y) {
  for (int i = 0; i < BURST_CHIPS; i++) {
    float progress = (seat->glow - (float)i * 0.1f) / 0.45f;
    if (progress <= 0 || progress >= 1) continue; // not yet, or landed
    float spread = (float)(i * 7 % BURST_CHIPS) * 14; // looks random, but isn't
    float fall = progress * progress; // falling things speed up
    chip_draw(kinds_for_burst[i % 4], x + spread * (1 - fall),
              y - 58 + 58 * fall, CHIP_SIZE);
  }
}

void seat_draw(struct seat *seat, float x, float y) {
  // The banner comes out from behind the panel, so draw it first.
  float out = ease_out(seat->banner);
  if (out > 0) {
    float banner_y = y + SEAT_PANEL_HEIGHT - SEAT_BANNER_HEIGHT * (1 - out);
    // It starts higher up, behind the panel, to fill the round corners.
    box_draw(x, banner_y - 2 * RADIUS, SEAT_WIDTH,
             SEAT_BANNER_HEIGHT + 2 * RADIUS, RADIUS, seat->banner_color);
    draw_banner_words(seat, x, banner_y);
  }

  // A gold box with a slightly smaller dark one on top looks like a border.
  uint32_t border = seat->is_turn ? GOLD : PANEL;
  if (seat->is_winner) {
    // cosf swings between 1 and -1, so this pulses between white and gold.
    border = mix(GOLD, WHITE, 0.5f + 0.5f * cosf(seat->glow * 6));
  }
  box_draw(x, y, SEAT_WIDTH, SEAT_PANEL_HEIGHT, RADIUS, border);
  box_draw(x + BORDER, y + BORDER, SEAT_WIDTH - 2 * BORDER,
           SEAT_PANEL_HEIGHT - 2 * BORDER, RADIUS - BORDER, PANEL);

  float left = x + PADDING;
  for (int i = 0; i < HAND_MAX; i++) {
    if (seat->has_cards) {
      gs_matrix_push();
      gs_matrix_translate3f(left, y + PADDING - 2, 0);
      obs_source_video_render(seat->cards[i]);
      gs_matrix_pop();
      if (seat->is_folded) {
        box_draw(left, y + PADDING - 2, CARD_WIDTH, CARD_HEIGHT,
                 CARD_WIDTH * 0.14f, FOLDED_SHADE);
      }
    }
    left += CARD_WIDTH + 6;
  }

  left += 8;
  float width = x + SEAT_WIDTH - PADDING - left;
  bool has_right_side = seat->has_chance || seat->is_winner;
  text_draw(seat->name, left, y + 14, width, 40, ALIGN_LEFT);
  float chips_width = has_right_side ? width * 0.58f : width;
  if (seat->is_folded) {
    text_draw(seat->chips, left, y + 60, chips_width, 40, ALIGN_LEFT);
  } else {
    chip_draw(counter_value(&seat->chip_counter), left, y + 66, CHIP_SIZE);
    text_draw(seat->chips, left + CHIP_SIZE + 6, y + 60,
              chips_width - CHIP_SIZE - 10, 40, ALIGN_LEFT);
    if (seat->is_winner) draw_burst(seat, left, y + 66);
  }

  if (seat->is_winner && out > 0) {
    // "+150" grows out of the middle of its line.
    float height = 40 * out;
    text_draw(seat->chance, left + chips_width, y + 80 - height / 2,
              width - chips_width, height, ALIGN_RIGHT);
  }

  if (seat->has_chance) {
    text_draw(seat->chance, left + chips_width, y + 60, width - chips_width, 40,
              ALIGN_RIGHT);
    // A bar along the bottom: full means certain to win.
    float full = SEAT_WIDTH - 2 * PADDING;
    box_draw(x + PADDING, y + SEAT_PANEL_HEIGHT - BORDER - BAR_HEIGHT - 2,
             full * seat->win_chance, BAR_HEIGHT, BAR_HEIGHT / 2.0f, GREEN);
  }

  // See-through black over everything. The first two digits of a colour say how
  // solid it is: 00 is invisible and FF is solid.
  uint32_t solid = (uint32_t)(0x99 * seat->shade);
  if (solid > 0) {
    box_draw(x, y, SEAT_WIDTH, SEAT_PANEL_HEIGHT, RADIUS, solid << 24);
  }
}
