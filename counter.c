#include "counter.h"

float ease_out(float progress) {
  float left = 1 - progress;
  return 1 - left * left * left;
}

float move_towards(float value, bool is_on, float seconds, float length) {
  value += (is_on ? seconds : -seconds) / length;
  if (value < 0) return 0;
  if (value > 1) return 1;
  return value;
}

uint32_t counter_value(const struct counter *counter) {
  if (counter->time >= counter->length) return counter->to;
  // Unsigned numbers can't go below zero, so subtract as decimals.
  double difference = (double)counter->to - (double)counter->from;
  double progress = ease_out(counter->time / counter->length);
  return (uint32_t)((double)counter->from + difference * progress + 0.5);
}

void counter_run(struct counter *counter, uint32_t from, uint32_t to,
                 float length) {
  counter->from = from;
  counter->to = to;
  counter->time = 0;
  counter->length = length;
}

void counter_go_to(struct counter *counter, uint32_t to, float length) {
  if (counter->to == to) return;
  counter_run(counter, counter_value(counter), to, length);
}

bool counter_tick(struct counter *counter, float seconds) {
  uint32_t before = counter_value(counter);
  if (counter->time < counter->length) counter->time += seconds;
  return counter_value(counter) != before;
}
