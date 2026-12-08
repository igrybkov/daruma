// Host test of emoji in text (daruma/emoji.h): splitting text into plain
// runs and emoji, and reading an emoji's pixels.
//
//   c++ -std=c++17 -Wall -Wextra -I src tests/test_emoji.cpp \
//       -o /tmp/test_emoji && /tmp/test_emoji

#include <cstdio>
#include <string>
#include <vector>

#include "esphome/components/daruma/emoji.h"

using namespace Daruma;

static int failures = 0;

#define CHECK(cond) \
  do { \
    if (!(cond)) { \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++; \
    } \
  } while (0)

// A small set, sorted as the build sorts it.
enum { KEYCAP_1, HEART, FLAG_UA, TOMATO, MAN, MAN_CODING, LAPTOP, COUNT };
static const uint32_t KEYS[] = {
    0x31,    0x20E3,            // 1️⃣
    0x2764,                     // ❤
    0x1F1FA, 0x1F1E6,           // 🇺🇦
    0x1F345,                    // 🍅
    0x1F468,                    // 👨
    0x1F468, 0x200D,  0x1F4BB,  // 👨‍💻
    0x1F4BB,                    // 💻
};
static const uint32_t KEY_AT[] = {0, 2, 3, 5, 6, 7, 10, 11};
static const EmojiGlyph GLYPHS[COUNT] = {};
static const EmojiSet SET{KEYS, KEY_AT, GLYPHS, COUNT, nullptr, 2, 3};

// The text font: ASCII only.
static bool ascii(uint32_t cp) { return cp >= 0x20 && cp < 0x7F; }

// The pieces as a string: text in quotes, emoji as #index.
static std::string show(const std::string &text, const EmojiSet *set = &SET) {
  std::string out;
  for (const auto &p : split_text(text, set, ascii)) {
    if (!out.empty())
      out += " ";
    out += p.emoji < 0 ? "'" + text.substr(p.begin, p.end - p.begin) + "'" : "#" + std::to_string(p.emoji);
  }
  return out;
}

static void test_find() {
  const uint32_t man_coding[] = {0x1F468, 0x200D, 0x1F4BB};
  CHECK(SET.find(man_coding, 3) == MAN_CODING);
  CHECK(SET.find(man_coding, 1) == MAN);
  CHECK(SET.find(man_coding, 2) == -1);
  const uint32_t none[] = {0x1F600};
  CHECK(SET.find(none, 1) == -1);
}

static void test_plain_text() {
  CHECK(show("Hi there") == "'Hi there'");
  CHECK(show("") == "");
  // Digits stay text unless they ask for the keycap.
  CHECK(show("12") == "'12'");
}

static void test_single_emoji() {
  CHECK(show("\U0001F345 Focus") == "#" + std::to_string(TOMATO) + " ' Focus'");
  CHECK(show("a\U0001F345b") == "'a' #" + std::to_string(TOMATO) + " 'b'");
  // U+FE0F after the heart belongs to it.
  CHECK(show("❤️!") == "#" + std::to_string(HEART) + " '!'");
  CHECK(show("❤") == "#" + std::to_string(HEART));
}

static void test_sequences() {
  CHECK(show("\U0001F468‍\U0001F4BB") == "#" + std::to_string(MAN_CODING));
  CHECK(show("\U0001F1FA\U0001F1E6") == "#" + std::to_string(FLAG_UA));
  CHECK(show("1️⃣") == "#" + std::to_string(KEYCAP_1));
  CHECK(show("1⃣") == "#" + std::to_string(KEYCAP_1));
}

static void test_fallbacks() {
  // A joined emoji the set lacks: its parts, without the joiner.
  CHECK(show("\U0001F468‍\U0001F4BB‍\U0001F345") ==
        "#" + std::to_string(MAN_CODING) + " #" + std::to_string(TOMATO));
  CHECK(show("\U0001F468‍\U0001F9B0") == "#" + std::to_string(MAN));
  // A skin tone goes with its emoji and picks nothing.
  CHECK(show("\U0001F468\U0001F3FD!") == "#" + std::to_string(MAN) + " '!'");
  CHECK(show("\U0001F468\U0001F3FD‍\U0001F4BB") == "#" + std::to_string(MAN_CODING));
  // Stray pieces drop.
  CHECK(show("a‍b") == "'a' 'b'");
  CHECK(show("️a") == "'a'");
  CHECK(show("\U0001F3FD") == "");
  CHECK(show("\U0001F600 ok") == "' ok'");
  // A lone regional indicator is no flag.
  CHECK(show("\U0001F1FA") == "");
}

static void test_without_a_set() {
  CHECK(show("\U0001F345 Focus", nullptr) == "' Focus'");
  EmojiSet empty{KEYS, KEY_AT, GLYPHS, 0, nullptr, 2, 3};
  CHECK(show("\U0001F345a", &empty) == "'a'");
}

static void test_broken_utf8() {
  CHECK(show(std::string("a\xFF"
                         "b")) == "'a' 'b'");
  CHECK(show(std::string("a\xE2\x9D")) == "'a'");
}

struct Px {
  int x, y, color, alpha, max;
};

static void test_pixels() {
  // 2x2, two colors: red, blue / blue, red. Alpha 3, 0, 1, 3.
  static const uint8_t DATA[] = {0xF8, 0x00, 0x00, 0x1F, 0x01, 0x10, 0xC7};
  static const EmojiGlyph G[] = {{2, 2, 2, 0}};
  const EmojiSet set{KEYS, KEY_AT, G, 1, DATA, 2, 1};
  std::vector<Px> got;
  emoji_pixels(set, G[0], [&](int x, int y, int c, int a, int m) { got.push_back({x, y, c, a, m}); });
  CHECK(got.size() == 3);
  if (got.size() == 3) {
    CHECK(got[0].x == 0 && got[0].y == 0 && got[0].color == 0xF800 && got[0].alpha == 3 && got[0].max == 3);
    CHECK(got[1].x == 0 && got[1].y == 1 && got[1].color == 0x001F && got[1].alpha == 1);
    CHECK(got[2].x == 1 && got[2].y == 1 && got[2].color == 0xF800 && got[2].alpha == 3);
  }
}

static void test_mask_pixels() {
  std::vector<Px> got;
  // A mask with 1-bit alpha: 3x1, on off on.
  static const uint8_t MASK[] = {0xA0};
  static const EmojiGlyph M[] = {{3, 1, 0, 0}};
  const EmojiSet mono{KEYS, KEY_AT, M, 1, MASK, 1, 1};
  emoji_pixels(mono, M[0], [&](int x, int y, int c, int a, int m) { got.push_back({x, y, c, a, m}); });
  CHECK(got.size() == 2);
  if (got.size() == 2) {
    CHECK(got[0].x == 0 && got[0].color == -1 && got[0].alpha == 1 && got[0].max == 1);
    CHECK(got[1].x == 2);
  }
}

int main() {
  test_find();
  test_plain_text();
  test_single_emoji();
  test_sequences();
  test_fallbacks();
  test_without_a_set();
  test_broken_utf8();
  test_pixels();
  test_mask_pixels();
  if (failures == 0)
    std::printf("ok\n");
  return failures == 0 ? 0 : 1;
}
