// Host test of how happiness fades and how far a nudge lowers it
// (daruma/mood_rules.h).
//
//   c++ -std=c++17 -Wall -Wextra -I src/esphome/components/daruma \
//       tests/test_mood_rules.cpp -o /tmp/test_mood_rules && /tmp/test_mood_rules

#include <cstdio>

#include "mood_rules.h"

using namespace Daruma::Mood;

static int failures = 0;

#define CHECK(cond) \
  do { \
    if (!(cond)) { \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++; \
    } \
  } while (0)

static void test_add() {
  // A rise from a bad mood starts at 0.
  CHECK(add(-100, 10, true) == 10);
  CHECK(add(-40, 1, true) == 1);
  // From a good mood or 0 it just adds.
  CHECK(add(30, 10, true) == 40);
  CHECK(add(0, 10, true) == 10);
  // A drop, or no change, is plain.
  CHECK(add(-40, -10, true) == -50);
  CHECK(add(-40, 0, true) == -40);
  CHECK(add(20, -10, true) == 10);
  // Without bounce, a rise is plain too.
  CHECK(add(-100, 10, false) == -90);
}

static void test_fade() {
  // Zero stays put.
  CHECK(fade(0, 5, 15) == 0);
  // A good mood fades by its own percent.
  CHECK(fade(80, 5, 15) == 76);
  CHECK(fade(100, 10, 50) == 90);
  // A bad mood fades by the other percent.
  CHECK(fade(-80, 5, 15) == -68);
  CHECK(fade(-100, 10, 50) == -50);
  // At least one point, either way.
  CHECK(fade(3, 5, 15) == 2);
  CHECK(fade(-3, 5, 15) == -2);
  CHECK(fade(1, 5, 15) == 0);
  CHECK(fade(-1, 5, 15) == 0);
  // 0 percent keeps that side.
  CHECK(fade(40, 0, 15) == 40);
  CHECK(fade(-40, 5, 0) == -40);
  CHECK(fade(-40, 0, 15) == -34);
  CHECK(fade(40, 5, 0) == 38);
  // One point is enough to fade, and a stopped side keeps it.
  CHECK(fade(1, 0, 15) == 1);
  CHECK(fade(-1, 5, 0) == -1);
  // 1 percent still fades.
  CHECK(fade(100, 1, 15) == 99);
  CHECK(fade(-100, 5, 1) == -99);
  // A full fade lands on 0, never past it.
  CHECK(fade(60, 100, 100) == 0);
  CHECK(fade(-60, 100, 100) == 0);
}

static void test_fade_settles_faster_when_sad() {
  // Same size, opposite sign: the bad mood is gone sooner.
  int good = 60;
  int bad = -60;
  int ticks_good = 0;
  int ticks_bad = 0;
  while (good > 50) {
    good = fade(good, 5, 15);
    ticks_good++;
  }
  while (bad < -50) {
    bad = fade(bad, 5, 15);
    ticks_bad++;
  }
  CHECK(ticks_bad == 2);
  CHECK(ticks_good == 5);
}

static void test_lower() {
  // A nudge above the floor goes down by its amount.
  CHECK(lower(30, 10, 0) == 20);
  CHECK(lower(10, 10, 0) == 0);
  // It stops at the floor.
  CHECK(lower(5, 10, 0) == 0);
  CHECK(lower(-25, 10, -30) == -30);
  // At or below the floor it does nothing.
  CHECK(lower(0, 10, 0) == 0);
  CHECK(lower(-40, 10, 0) == -40);
  CHECK(lower(-30, 10, -30) == -30);
  // A nudge never raises happiness.
  CHECK(lower(-40, -10, 0) == -40);
  // A floor of -100 is the old, plain subtraction.
  CHECK(lower(-60, 10, -100) == -70);
  CHECK(lower(-95, 10, -100) == -100);
}

static void test_neglect_then_one_pet() {
  // A day behind with no attention: sad by the end of it.
  int h = 0;
  for (int hour = 0; hour < 9; hour++) {
    h = lower(h, 10, -100);
    for (int tick = 0; tick < 3; tick++)
      h = fade(h, 5, 3);
  }
  CHECK(h < -50);
  // One pet: neutral at once.
  h = add(h, 10, true);
  CHECK(h == 10);
}

static void test_nudges_never_reach_sad() {
  // A whole workday behind on the goal: a nudge every hour, the fade
  // three times an hour. With the floor at 0 the device ends neutral.
  int h = 0;
  for (int hour = 0; hour < 10; hour++) {
    h = lower(h, 10, 0);
    for (int tick = 0; tick < 3; tick++)
      h = fade(h, 5, 15);
  }
  CHECK(h == 0);
  CHECK(h >= -50);
}

int main() {
  test_add();
  test_fade();
  test_fade_settles_faster_when_sad();
  test_lower();
  test_nudges_never_reach_sad();
  test_neglect_then_one_pet();
  if (failures != 0) {
    std::printf("%d failure(s)\n", failures);
    return 1;
  }
  std::printf("ok\n");
  return 0;
}
