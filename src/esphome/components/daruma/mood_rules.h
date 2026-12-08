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

// Happiness after one decay tick. `up_percent` fades a good mood,
// `down_percent` a bad one; 0 keeps that side as it is.
inline int fade(int happiness, int up_percent, int down_percent) {
  if (happiness == 0)
    return 0;
  const int percent = happiness > 0 ? up_percent : down_percent;
  if (percent <= 0)
    return happiness;
  const int size = happiness > 0 ? happiness : -happiness;
  const int step = std::max(size * percent / 100, 1);
  return happiness > 0 ? happiness - step : happiness + step;
}

// Happiness after a nudge down by `amount` that stops at `floor`. Already
// at or below the floor, it stays where it is.
inline int lower(int happiness, int amount, int floor) {
  if (happiness <= floor)
    return happiness;
  return std::max(happiness - amount, floor);
}

}  // namespace Mood
}  // namespace Daruma
