// Checks everything that works without OBS and without a network. Run it with `make test`.
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "action.h"
#include "counter.h"
#include "decode.h"
#include "feed.h"
#include "link.h"
#include "seating.h"
#include "websocket.h"

static size_t read_file(const char *path, uint8_t *bytes, size_t max) {
  FILE *file = fopen(path, "rb");
  assert(file != NULL);
  size_t size = fread(bytes, 1, max, file);
  fclose(file);
  assert(size > 0 && size < max);
  return size;
}

static void reads_the_flop(void) {
  uint8_t bytes[4096];
  struct game game = {0};
  size_t size = read_file("samples/flop.view.pb", bytes, sizeof bytes);
  assert(decode_game(bytes, size, &game) == DECODE_OK);

  assert(game.in_hand && game.pot == 6);
  assert(game.board_count == 3);
  assert(game.board[2].suit == SUIT_CLUBS && game.board[2].rank == 12);
  assert(game.player_count == 3);
  assert(strcmp(game.players[2].name, "Ola") == 0);
  assert(game.players[2].chips == 98);
  assert(game.players[1].is_turn && !game.players[2].is_turn);
  assert(game.players[2].hand[0].rank == 0); // face down so far

  size = read_file("samples/flop.cards.pb", bytes, sizeof bytes);
  assert(decode_hand(bytes, size, &game) == DECODE_OK);
  assert(game.players[2].hand[0].suit == SUIT_CLUBS);
  assert(game.players[2].hand[0].rank == 14);
  assert(game.players[2].hand[1].rank == 4);
  assert(game.players[0].hand[0].rank == 0); // someone else's stays hidden
}

static void finds_the_winner(void) {
  uint8_t bytes[4096];
  struct game game = {0};
  size_t size = read_file("samples/flop.view.pb", bytes, sizeof bytes);
  assert(decode_game(bytes, size, &game) == DECODE_OK);
  assert(!game.is_over);

  // Two pots, both won by Mia.
  size = read_file("samples/side_pots.view.pb", bytes, sizeof bytes);
  assert(decode_game(bytes, size, &game) == DECODE_OK);
  assert(game.is_over);
  assert(game.players[0].prize == 150 && game.players[0].won_with != 0);
  assert(game.players[1].prize == 0 && game.players[2].prize == 0);

  // Nobody saw the cards, so we don't know the hand.
  size = read_file("samples/won_by_folds.view.pb", bytes, sizeof bytes);
  assert(decode_game(bytes, size, &game) == DECODE_OK);
  assert(game.is_over && game.players[2].prize == 2);
  assert(game.players[2].won_with == HAND_UNKNOWN);
}

// Three players on the flop. Ada has to act.
static struct game start_betting(void) {
  struct game game = {.in_hand = true, .street = 3, .pot = 6, .player_count = 3};
  const char *names[] = {"ada", "bo", "cy"};
  for (int i = 0; i < 3; i++) {
    snprintf(game.players[i].uid, sizeof game.players[i].uid, "%s", names[i]);
    game.players[i].chips = 100;
  }
  game.players[0].is_turn = true;
  return game;
}

// `who` pays and the turn goes on to `next` (-1 for nobody). Checks what we
// make of it.
static void play(struct game *game, int who, uint32_t pays, int next,
                 enum action action, uint32_t amount) {
  struct game now = *game;
  for (int i = 0; i < 3; i++) {
    struct player *player = &now.players[i];
    player->is_turn = i == next;
    // The server doesn't send these, so they must come from `game`.
    player->action = ACTION_NONE;
    player->action_number = 0;
  }
  now.players[who].chips -= pays;
  now.players[who].bet += pays;
  unsigned number = game->players[who].action_number;
  action_find(game, &now);
  assert(now.players[who].action == action);
  assert(now.players[who].action_amount == amount);
  assert(now.players[who].action_number == number + 1);
  assert(now.players[who].is_action_current);
  *game = now;
}

static void sees_what_players_do(void) {
  struct game game = start_betting();
  play(&game, 0, 0, 1, ACTION_CHECK, 0);
  play(&game, 1, 10, 2, ACTION_BET, 10);
  play(&game, 2, 30, 0, ACTION_RAISE, 30);
  play(&game, 0, 100, 1, ACTION_ALL_IN, 100);

  struct game same = game; // e.g. only a win chance changed: nothing new
  action_find(&game, &same);
  assert(same.players[0].action_number == game.players[0].action_number);
  assert(same.players[2].action == ACTION_RAISE);

  struct game now = game;
  now.players[1].folded = true;
  now.players[1].is_turn = false;
  now.players[2].is_turn = true;
  action_find(&game, &now);
  assert(now.players[1].action == ACTION_FOLD);
  assert(now.players[2].action == ACTION_RAISE); // not touched

  // The last call ends the hand: all bets are gone and Cy has won already.
  struct game over = now;
  over.street = 6;
  over.is_over = true;
  for (int i = 0; i < 3; i++) over.players[i].bet = 0;
  over.players[2].is_turn = false;
  over.players[2].prize = 216;
  over.players[2].chips = 216;
  action_find(&now, &over);
  assert(over.players[2].action == ACTION_ALL_IN);
  assert(!over.players[0].is_action_current);
  assert(over.players[0].action_number == now.players[0].action_number);

  // A new hand starts with only the blinds.
  struct game next = start_betting();
  next.street = 2;
  next.players[1].bet = 1;
  next.players[2].bet = 2;
  action_find(&over, &next);
  assert(next.players[0].action == ACTION_NONE);
  assert(next.players[1].action == ACTION_BLIND);
  assert(next.players[2].action_amount == 2);
}

// With two players, the one who ends a street can also start the next one.
static void sees_a_check_that_ends_the_street(void) {
  struct game before = start_betting();
  struct game now = before;
  now.street = 4;
  action_find(&before, &now);
  assert(now.players[0].action == ACTION_CHECK && now.players[0].is_turn);

  now = before; // and a call that does
  before.players[0].bet = 2;
  before.players[1].bet = 10;
  now.street = 4;
  now.players[0].chips = 92;
  action_find(&before, &now);
  assert(now.players[0].action == ACTION_CALL);
  assert(now.players[0].action_amount == 8);

  struct game empty = {0}; // we just connected, so we can't know
  now = start_betting();
  action_find(&empty, &now);
  assert(now.players[0].action == ACTION_NONE);
}

static void reads_frames(void) {
  struct frame frame;
  // Straight from the examples in the standard, RFC 6455.
  const uint8_t hello[] = {0x81, 0x05, 'H', 'e', 'l', 'l', 'o'};
  for (size_t i = 0; i < sizeof hello; i++) {
    assert(frame_read(hello, i, &frame) == FRAME_INCOMPLETE);
  }
  assert(frame_read(hello, sizeof hello, &frame) == FRAME_OK);
  assert(frame.kind == FRAME_TEXT && frame.is_last);
  assert(frame.start == 2 && frame.length == 5);

  const uint8_t mask[] = {0x37, 0xfa, 0x21, 0x3d};
  const uint8_t masked[] = {0x81, 0x85, 0x37, 0xfa, 0x21, 0x3d,
                            0x7f, 0x9f, 0x4d, 0x51, 0x58};
  uint8_t out[5 + FRAME_HEADER_MAX];
  assert(frame_write(FRAME_TEXT, hello + 2, 5, mask, out) == sizeof masked);
  assert(memcmp(out, masked, sizeof masked) == 0);
  assert(frame_read(masked, sizeof masked, &frame) == FRAME_BROKEN);

  // Longer ones have their length in 2 or 8 extra bytes.
  static uint8_t big[65536 + 10] = {0x82, 127, 0, 0, 0, 0, 0, 1, 0, 0};
  assert(frame_read(big, sizeof big - 1, &frame) == FRAME_INCOMPLETE);
  assert(frame_read(big, sizeof big, &frame) == FRAME_OK);
  assert(frame.start == 10 && frame.length == 65536);
  const uint8_t medium[4 + 256] = {0x01, 126, 1, 0};
  assert(frame_read(medium, sizeof medium, &frame) == FRAME_OK);
  assert(frame.start == 4 && frame.length == 256 && !frame.is_last);
  static uint8_t sent[65536 + FRAME_HEADER_MAX];
  assert(frame_write(FRAME_TEXT, big, 65536, mask, sent) == sizeof sent);
  assert(sent[1] == (0x80 | 127) && sent[7] == 1);

  // Never believe a length that's far too big, or a ping in pieces.
  const uint8_t huge[] = {0x81, 127, 255, 255, 255, 255, 255, 255, 255, 255};
  assert(frame_read(huge, sizeof huge, &frame) == FRAME_BROKEN);
  const uint8_t half_ping[] = {0x09, 0};
  assert(frame_read(half_ping, sizeof half_ping, &frame) == FRAME_BROKEN);
}

static void counts_up_and_down(void) {
  struct counter counter = {0};
  counter_run(&counter, 100, 250, 1.5f);
  assert(counter_value(&counter) == 100);
  uint32_t last = 100;
  for (int i = 0; i < 100; i++) {
    counter_tick(&counter, 1 / 60.0f);
    assert(counter_value(&counter) >= last && counter_value(&counter) <= 250);
    last = counter_value(&counter);
  }
  assert(last == 250);
  assert(!counter_tick(&counter, 1)); // nothing more to do

  counter_go_to(&counter, 0, 0.4f); // and down, past the end in one step
  counter_tick(&counter, 0.1f);
  assert(counter_value(&counter) < 250 && counter_value(&counter) > 0);
  counter_tick(&counter, 5);
  assert(counter_value(&counter) == 0);
}

// Damaged data must never crash, and a failure must not change the game.
static void survives_damaged_data(void) {
  uint8_t good[4096];
  size_t size = read_file("samples/side_pots.view.pb", good, sizeof good);

  for (size_t i = 0; i < size; i++) {
    for (int bit = 0; bit < 8; bit++) {
      uint8_t bad[4096];
      memcpy(bad, good, size);
      bad[i] ^= (uint8_t)(1 << bit); // flip one bit

      struct game game;
      memset(&game, 0x55, sizeof game);
      struct game before = game;
      if (decode_game(bad, size, &game) != DECODE_OK) {
        assert(memcmp(&game, &before, sizeof game) == 0);
      }
      (void)decode_game(bad, i, &game); // and cut off halfway
    }
  }

  struct game game = {0};
  assert(decode_game(good, 0, &game) == DECODE_BROKEN);
}

static void refuses_a_newer_version(void) {
  uint8_t bytes[4096];
  struct game game = {0};
  size_t size = read_file("samples/flop.view.pb", bytes, sizeof bytes);
  assert(bytes[0] == 0x08 && bytes[1] == 1); // field 1 (v) is 1
  bytes[1] = 2;
  assert(decode_game(bytes, size, &game) == DECODE_TOO_NEW);
  assert(game.player_count == 0);
}

// Writes a sample file as hex, the way the server sends it.
static const char *sample_hex(const char *path, char *hex) {
  uint8_t bytes[4096];
  size_t size = read_file(path, bytes, sizeof bytes);
  for (size_t i = 0; i < size; i++) snprintf(hex + i * 2, 3, "%02x", bytes[i]);
  return hex;
}

static struct feed feed; // too big to keep creating on the stack
static char message[65536];

static void follows_a_live_game(void) {
  static char flop[8192], turn[8192], cards[8192];
  sample_hex("samples/flop.view.pb", flop);
  sample_hex("samples/turn.view.pb", turn);
  sample_hex("samples/flop.cards.pb", cards);
  struct game game;

  feed_reset(&feed);
  assert(feed_message(&feed, "{\"IdentityToken\":{}}") == FEED_NOTHING);
  snprintf(message, sizeof message,
           "{\"InitialSubscription\":{\"database_update\":{\"tables\":["
           "{\"table_name\":\"broadcast_game_pb\",\"updates\":[{\"deletes\":[],"
           "\"inserts\":[\"[\\\"g-1\\\",\\\"%s\\\"]\"]}]},"
           "{\"table_name\":\"broadcast_seats_pb\",\"updates\":[{\"deletes\":[],"
           "\"inserts\":[\"[\\\"g-1:ola\\\",\\\"g-1\\\",\\\"ola\\\",\\\"%s\\\"]\"]}]}"
           "]}}}",
           flop, cards);
  assert(feed_message(&feed, message) == FEED_CHANGED);
  assert(feed_game(&feed, &game) == DECODE_OK);
  assert(game.board_count == 3 && game.players[2].hand[0].rank == 14);

  // Win chances come as numbers, and only for those still playing.
  assert(!game.players[2].has_win_chance);
  assert(feed_message(&feed,
                      "{\"TransactionUpdate\":{\"status\":{\"Committed\":{"
                      "\"tables\":[{\"table_name\":\"broadcast_equities\","
                      "\"updates\":[{\"deletes\":[],\"inserts\":[\"[\\\"g-1:ola"
                      "\\\",\\\"g-1\\\",\\\"ola\\\",0.25,\\\"k\\\"]\"]}]}]}}}}") ==
         FEED_CHANGED);
  assert(feed_game(&feed, &game) == DECODE_OK);
  assert(game.players[2].has_win_chance && game.players[2].win_chance == 0.25f);
  assert(!game.players[0].has_win_chance);

  // The turn: the old row goes, the new one comes, and the hand stays.
  snprintf(message, sizeof message,
           "{\"TransactionUpdate\":{\"status\":{\"Committed\":{\"tables\":["
           "{\"table_name\":\"broadcast_game_pb\",\"updates\":[{"
           "\"deletes\":[\"[\\\"g-1\\\",\\\"%s\\\"]\"],"
           "\"inserts\":[\"[\\\"g-1\\\",\\\"%s\\\"]\"]}]}]}}}}",
           flop, turn);
  assert(feed_message(&feed, message) == FEED_CHANGED);
  assert(feed_game(&feed, &game) == DECODE_OK);
  assert(game.board_count == 4 && game.players[2].hand[0].rank == 14);

  // Cut off anywhere, it must be refused without crashing.
  size_t length = strlen(message);
  for (size_t cut = 0; cut < length; cut += 7) {
    char last = message[cut];
    message[cut] = '\0';
    assert(feed_message(&feed, message) == FEED_BROKEN);
    message[cut] = last;
  }

  // The stream stops: the row goes and nothing comes instead.
  snprintf(message, sizeof message,
           "{\"TransactionUpdate\":{\"status\":{\"Committed\":{\"tables\":["
           "{\"table_name\":\"broadcast_game_pb\",\"updates\":[{"
           "\"deletes\":[\"[\\\"g-1\\\",\\\"%s\\\"]\"],\"inserts\":[]}]}]}}}}",
           turn);
  assert(feed_message(&feed, message) == FEED_CHANGED);
  assert(feed.view_size == 0);
  assert(feed_message(&feed, "{\"SubscriptionError\":{}}") == FEED_REFUSED);
}

static void reads_links(void) {
  struct target target;
  assert(link_parse("https://rawpoker.app/live/?t=abcdefghij_klmnopqrst-uv",
                    &target));
  assert(strcmp(target.token, "abcdefghij_klmnopqrst-uv") == 0);
  assert(strcmp(target.host, "https://maincloud.spacetimedb.com") == 0);
  assert(strcmp(target.database, "raw-poker") == 0);

  assert(link_parse("https://x/?w=seat&t=abcdefghijklmnopqrstuv&db=test"
                    "&host=http%3A%2F%2F127.0.0.1%3A3999/ ",
                    &target));
  assert(strcmp(target.host, "http://127.0.0.1:3999") == 0);
  assert(strcmp(target.database, "test") == 0);

  // A key on its own.
  assert(link_parse(" abcdefghij_klmnopqrst-uv\n", &target));
  assert(strcmp(target.token, "abcdefghij_klmnopqrst-uv") == 0);
  assert(strcmp(target.host, "https://maincloud.spacetimedb.com") == 0);
  assert(strcmp(target.database, "raw-poker") == 0);
  assert(!link_parse("abcdefghijklmnopqrstu", &target)); // 21, one too short
  assert(!link_parse("abcdefghijk lmnopqrstuvwxyz", &target));
  assert(!link_parse("abcdefghijklmnopqrstuvwxyz\"]", &target));
  assert(!link_parse("rawpoker.app/live/abcdefghijklmnop", &target));
  assert(!link_parse("abcdefghijabcdefghijabcdefghijabcdefghijabcdefghij"
                     "abcdefghijabcde", &target)); // 65, one too long

  // Old links become keys, however they were copied. Test links stay whole.
  const char *links[] = {
      "https://rawpoker.app/live/?t=abcdefghij_klmnopqrst-uv",
      "rawpoker.app/live/?t=abcdefghij_klmnopqrst-uv",
      " https://rawpoker.app/live/?t=abcdefghij_klmnopqrst-uv&w=seat&seat=3\n",
      " abcdefghij_klmnopqrst-uv ",
  };
  char text[200];
  for (int i = 0; i < 4; i++) {
    snprintf(text, sizeof text, "%s", links[i]);
    link_shorten(text);
    assert(strcmp(text, "abcdefghij_klmnopqrst-uv") == 0);
  }
  const char *kept[] = {"https://x/?t=abcdefghijklmnopqrstuv&db=test", "hello", ""};
  for (int i = 0; i < 3; i++) {
    snprintf(text, sizeof text, "%s", kept[i]);
    link_shorten(text);
    assert(strcmp(text, kept[i]) == 0);
  }

  assert(!link_parse("", &target));
  assert(!link_parse("https://rawpoker.app/live/", &target));
  assert(!link_parse("https://rawpoker.app/live/?t=", &target));
  assert(!link_parse("https://rawpoker.app/live/?t=tooshort", &target));
  assert(!link_parse("https://x/?t=abcdefghijklmnop%22%5D%2C12345", &target));
  assert(!link_parse("https://x/?t=abcdefghijklmnopqrstuv&host=file:///etc",
                     &target));
}

// A game with these players. Each letter is one of them.
static struct game game_with(const char *letters) {
  struct game game = {.player_count = (int)strlen(letters)};
  for (int i = 0; i < game.player_count; i++) {
    game.players[i].uid[0] = letters[i];
    game.players[i].chips = (uint32_t)letters[i];
  }
  return game;
}

static void assert_places(struct seating *seating, const char *letters,
                          const char *expected) {
  struct game game = game_with(letters);
  seating_arrange(seating, &game);
  assert(game.player_count == (int)strlen(expected));
  for (int i = 0; i < game.player_count; i++) {
    bool is_empty = expected[i] == '-';
    assert(seating_is_taken(&game, i) == !is_empty);
    if (is_empty) continue;
    assert(game.players[i].uid[0] == expected[i]);
    assert(game.players[i].chips == (uint32_t)expected[i]); // all of them moved
  }
}

static void keeps_everyone_in_place(void) {
  struct seating seating = {0};
  assert_places(&seating, "MO", "MO");
  assert_places(&seating, "MRO", "MOR"); // R joins in between
  assert_places(&seating, "RO", "-OR");  // M leaves
  assert_places(&seating, "RMO", "MOR"); // and comes back to the same place
  assert_places(&seating, "OR", "-OR");
  assert_places(&seating, "XOR", "XOR"); // or someone new takes it
  assert_places(&seating, "", "");
  assert_places(&seating, "ABCDEFGH", "ABCDEFGH"); // another game
  assert_places(&seating, "HGFEDCBZ", "ZBCDEFGH"); // full, and one is new
}

static void marks_who_is_out(void) {
  struct seating seating = {0};
  struct game game = game_with("MRO");
  game.players[1].chips = 0; // R is all in, or has just lost
  seating_arrange(&seating, &game);
  assert(game.player_count == 3 && !game.players[1].is_out);

  game = game_with("MO"); // the next deal is without R
  seating_arrange(&seating, &game);
  assert(game.player_count == 3);
  assert(game.players[1].uid[0] == 'R' && game.players[1].is_out);
  assert(!game.players[0].is_out && !game.players[2].is_out);

  game = game_with("M"); // O leaves with chips, so O isn't out
  seating_arrange(&seating, &game);
  assert(game.player_count == 2 && game.players[1].is_out);

  game = game_with("MR"); // R is back
  seating_arrange(&seating, &game);
  assert(!game.players[1].is_out && game.players[1].chips == 'R');

  game.players[1].chips = 0;
  seating_arrange(&seating, &game);
  game = game_with("MX"); // someone new takes R's place
  seating_arrange(&seating, &game);
  assert(game.players[1].uid[0] == 'X' && !game.players[1].is_out);

  game.players[1].chips = 0;
  seating_arrange(&seating, &game);
  seating_new_game(&seating);
  game = game_with("M");
  seating_arrange(&seating, &game);
  assert(game.player_count == 1);
}

int main(void) {
  marks_who_is_out();
  keeps_everyone_in_place();
  reads_the_flop();
  finds_the_winner();
  sees_what_players_do();
  sees_a_check_that_ends_the_street();
  reads_frames();
  counts_up_and_down();
  survives_damaged_data();
  refuses_a_newer_version();
  follows_a_live_game();
  reads_links();
  puts("All tests passed.");
  return 0;
}
