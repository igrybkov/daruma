#pragma once

// How happiness moves on its own. Happiness runs from -100 to 100; the
// hub shows Sad below -50 and Happy above 50.
//
// Neglect may make the device sad, but any attention brings it straight
// back. So it reads as a cheerful partner, not a
// pet that needs care. Three rules do that:
//
//   add     a good thing (a pet, a pomodoro) first lifts a bad mood to 0,
//           then adds its amount. One pet ends any sadness.
//   fade    each decay tick moves happiness toward 0 by a percent of
//           itself, at least 1 point. Good and bad moods fade at their
//           own rates; a bad one slowly, so neglect can build up.
//   lower   a nudge (behind on the daily goal) takes happiness down, but
//           never below a floor.
//
// Plain C++ with no ESPHome includes, so a host test can check it
// (tests/test_mood_rules.cpp).

#include <algorithm>

namespace Daruma {
namespace Mood {

// Happiness after a change by `delta`. With `bounce`, a rise starts from
// 0 when happiness is below it.
inline int add(int happiness, int delta, bool bounce) {
  if (bounce && delta > 0)
    return std::max(happiness, 0) + delta;
  return happiness + delta;
}

// One fade step for a mood of `size` points: `percent` of it, at least 1.
// A percent of 0 or less stops the fade.
inline int fade_step(int size, int percent) { return percent > 0 ? std::max(size * percent / 100, 1) : 0; }

// Happiness after one decay tick. `up_percent` fades a good mood,
// `down_percent` a bad one.
inline int fade(int happiness, int up_percent, int down_percent) {
  if (happiness > 0)
    return happiness - fade_step(happiness, up_percent);
  if (happiness < 0)
    return happiness + fade_step(-happiness, down_percent);
  return 0;
}

// Happiness after a nudge down by `amount` that stops at `floor`. Already
// at or below the floor, it stays where it is.
inline int lower(int happiness, int amount, int floor) {
  return std::min(happiness, std::max(happiness - amount, floor));
}

}  // namespace Mood
}  // namespace Daruma
