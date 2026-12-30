#include "board.h"

#include "card.h"

#define CARD_WIDTH 250
#define GAP 20

void board_create(struct board *board) {
  board->count = 0;
  for (int i = 0; i < BOARD_MAX; i++) {
    board->cards[i] = card_new(CARD_WIDTH, BOARD_HEIGHT);
  }
}

void board_destroy(struct board *board) {
  for (int i = 0; i < BOARD_MAX; i++) {
    obs_source_release(board->cards[i]);
  }
}

void board_show(struct board *board, const struct game *game) {
  board->count = game->board_count;
  for (int i = 0; i < game->board_count; i++) {
    card_show(board->cards[i], game->board[i]);
  }
}

void board_draw(struct board *board, float x, float y) {
  for (int i = 0; i < board->count; i++) {
    gs_matrix_push();
    gs_matrix_translate3f(x + (float)(i * (CARD_WIDTH + GAP)), y, 0);
    obs_source_video_render(board->cards[i]);
    gs_matrix_pop();
  }
  for (int i = board->count; i < BOARD_MAX; i++) {
    card_slot_draw(x + (float)(i * (CARD_WIDTH + GAP)), y, CARD_WIDTH,
                   BOARD_HEIGHT);
  }
}
