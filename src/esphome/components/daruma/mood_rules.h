#pragma once

// How happiness moves on its own. Happiness runs from -100 to 100; the
// hub shows Sad below -50 and Happy above 50.
//
// A bad mood should pass quickly and a good one should linger, so the
// device reads as a cheerful partner, not a pet that needs care. Two rules
// do that:
//
//   fade    each decay tick moves happiness toward 0 by a percent of
//           itself, at least 1 point. Good and bad moods fade at their
//           own rates.
//   lower   a nudge (behind on the daily goal) takes happiness down, but
//           never below a floor. Nudges alone can't make the device sad.
//
// Plain C++ with no ESPHome includes, so a host test can check it
// (tests/test_mood_rules.cpp).

#include <algorithm>

namespace Daruma {
namespace Mood {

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
