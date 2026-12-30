#ifndef COUNTER_H
#define COUNTER_H

#include <stdbool.h>
#include <stdint.h>

// A number that runs to its new value instead of jumping there. Knows nothing
// about drawing. Starts as all zeros.
struct counter {
  uint32_t from;
  uint32_t to;
  float time;   // seconds since it started running
  float length; // how many seconds it takes to get there
};

// Runs from one number to another in `length` seconds.
void counter_run(struct counter *counter, uint32_t from, uint32_t to,
                 float length);

// Runs from what it shows now. Does nothing if it's already on its way there.
void counter_go_to(struct counter *counter, uint32_t to, float length);

// Moves time forward. Returns true if the number to show is a different one.
bool counter_tick(struct counter *counter, float seconds);

uint32_t counter_value(const struct counter *counter);

// Moves `value` towards 1 if `is_on` and towards 0 if not, in `length` seconds.
// For things that slide or fade in and out.
float move_towards(float value, bool is_on, float seconds, float length);

// Turns steady movement from 0 to 1 into one that starts fast and ends softly.
float ease_out(float progress);

#endif
