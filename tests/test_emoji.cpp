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
static const EmojiSet SET{KEYS, KEY_AT, GLYPHS, COUNT, nullptr, 2, 3, 18};

// The text font: ASCII only.
static bool ascii(uint32_t cp) { return cp >= 0x20 && cp < 0x7F; }
// A font that claims every code point.
static bool every(uint32_t /*cp*/) { return true; }

// The pieces as a string: text in quotes, emoji as #index:bytes.
template<typename CanDraw> static std::string show_with(const std::string &text, const EmojiSet *set, CanDraw can) {
  std::string out;
  for (const auto &p : split_text(text, set, can)) {
    if (!out.empty())
      out += ' ';
    if (p.emoji == NO_EMOJI)
      out += "'" + text.substr(p.begin, p.end - p.begin) + "'";
    else
      out += "#" + std::to_string(p.emoji) + ":" + std::to_string(p.end - p.begin);
  }
  return out;
}

static std::string show(const std::string &text, const EmojiSet *set = &SET) { return show_with(text, set, ascii); }

static std::string emoji(int index, size_t bytes) { return "#" + std::to_string(index) + ":" + std::to_string(bytes); }

static void test_find_every_key() {
  for (size_t i = 0; i < COUNT; i++)
    CHECK(SET.find(KEYS + KEY_AT[i], KEY_AT[i + 1] - KEY_AT[i]) == (int) i);
}

static void test_find_misses() {
  const uint32_t man_coding[] = {0x1F468, 0x200D, 0x1F4BB};
  CHECK(SET.find(man_coding, 2) == NO_EMOJI);
  const uint32_t before_all[] = {0x30};
  CHECK(SET.find(before_all, 1) == NO_EMOJI);
  const uint32_t after_all[] = {0x1F600};
  CHECK(SET.find(after_all, 1) == NO_EMOJI);
  const uint32_t between[] = {0x1F400};
  CHECK(SET.find(between, 1) == NO_EMOJI);
  const uint32_t longer[] = {0x2764, 0x2764};
  CHECK(SET.find(longer, 2) == NO_EMOJI);
  const uint32_t keycap_prefix[] = {0x31};
  CHECK(SET.find(keycap_prefix, 1) == NO_EMOJI);
}

static void test_find_in_a_one_key_set() {
  static const uint32_t ONE_KEY[] = {0x1F345};  // 🍅 alone.
  static const uint32_t ONE_AT[] = {0, 1};
  const EmojiSet one{ONE_KEY, ONE_AT, GLYPHS, 1, nullptr, 2, 1, 18};
  CHECK(show("\U0001F345", &one) == emoji(0, 4));
}

static void test_utf8() {
  size_t i = 0;
  CHECK(utf8_next("\xC3\xA9", &i) == 0xE9 && i == 2);
  i = 0;
  CHECK(utf8_next("\xE2\x9D\xA4", &i) == 0x2764 && i == 3);
  i = 0;
  CHECK(utf8_next("\xF0\x9F\x8D\x85", &i) == 0x1F345 && i == 4);
  // A continuation byte, an invalid first byte, a cut sequence, a bad
  // continuation: 0, one byte on.
  i = 0;
  CHECK(utf8_next("\x80", &i) == 0 && i == 1);
  i = 0;
  CHECK(utf8_next("\xF8\x80\x80\x80\x80", &i) == 0 && i == 1);
  i = 0;
  CHECK(utf8_next("\xE2\x9D", &i) == 0 && i == 1);
  i = 0;
  CHECK(utf8_next("\xE2\x41\x41", &i) == 0 && i == 1);
  CHECK(utf8_length(0x7F) == 1 && utf8_length(0xC2) == 2 && utf8_length(0xEF) == 3 && utf8_length(0xF4) == 4);
  CHECK(utf8_length(0xBF) == 0 && utf8_length(0xF8) == 0);
}

static void test_plain_text() {
  CHECK(show("Hi there") == "'Hi there'");
  CHECK(show("").empty());
  // Digits stay text unless they ask for the keycap.
  CHECK(show("12") == "'12'");
}

static void test_single_emoji() {
  CHECK(show("\U0001F345 Focus") == emoji(TOMATO, 4) + " ' Focus'");
  CHECK(show("a\U0001F345b") == "'a' " + emoji(TOMATO, 4) + " 'b'");
  // U+FE0F after the heart belongs to it.
  CHECK(show("❤️!") == emoji(HEART, 6) + " '!'");
  CHECK(show("❤") == emoji(HEART, 3));
  // Text right after an emoji is a piece of its own.
  CHECK(show("1⃣a") == emoji(KEYCAP_1, 4) + " 'a'");
}

static void test_sequences() {
  CHECK(show("\U0001F468‍\U0001F4BB") == emoji(MAN_CODING, 11));
  CHECK(show("\U0001F1FA\U0001F1E6") == emoji(FLAG_UA, 8));
  CHECK(show("1️⃣") == emoji(KEYCAP_1, 7));
  CHECK(show("1⃣") == emoji(KEYCAP_1, 4));
}

static void test_skin_tones() {
  // A tone goes with its emoji and picks nothing: the lightest and the darkest.
  CHECK(show("\U0001F468\U0001F3FB!") == emoji(MAN, 8) + " '!'");
  CHECK(show("\U0001F468\U0001F3FF!") == emoji(MAN, 8) + " '!'");
  CHECK(show("\U0001F468\U0001F3FB‍\U0001F4BB") == emoji(MAN_CODING, 15));
  CHECK(show("\U0001F468\U0001F3FF‍\U0001F4BB") == emoji(MAN_CODING, 15));
}

static void test_fallbacks() {
  // A joined emoji the set lacks: its parts, without the joiner.
  CHECK(show("\U0001F468‍\U0001F4BB‍\U0001F345") == emoji(MAN_CODING, 11) + " " + emoji(TOMATO, 4));
  CHECK(show("\U0001F468‍\U0001F9B0") == emoji(MAN, 4));
  // Stray pieces drop.
  CHECK(show("a‍b") == "'a' 'b'");
  CHECK(show("️a") == "'a'");
  CHECK(show("\U0001F3FD").empty());
  CHECK(show("\U0001F600 ok") == "' ok'");
  // A lone regional indicator is no flag.
  CHECK(show("\U0001F1FA").empty());
}

static void test_parts_never_print() {
  // Even when the font claims them.
  CHECK(show_with("a‍b", &SET, every) == "'a' 'b'");
  CHECK(show_with("a⃣b", &SET, every) == "'a' 'b'");
  CHECK(show_with("a︎b", &SET, every) == "'a' 'b'");
  CHECK(show_with("a\U0001F3FBb", &SET, every) == "'a' 'b'");
}

static void test_without_a_set() {
  CHECK(show("\U0001F345 Focus", nullptr) == "' Focus'");
  const EmojiSet empty{KEYS, KEY_AT, GLYPHS, 0, nullptr, 2, 3, 18};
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

static std::vector<Px> pixels_of(const EmojiSet &set, const EmojiGlyph &g) {
  std::vector<Px> got;
  emoji_pixels(set, g, [&](int x, int y, int c, int a, int m) { got.push_back({x, y, c, a, m}); });
  return got;
}

static void test_pixels() {
  // A one-byte glyph first, then 2x2 with two colors: red, clear / blue,
  // blue, and alpha 3, 0, 1, 3. The clear pixel has no index, so the third
  // index, in the second byte, is the last pixel's.
  static const uint8_t DATA[] = {0x55, 0xF8, 0x00, 0x00, 0x1F, 0xC7, 0x01, 0x10};
  static const EmojiGlyph G[] = {{1, 1, 0, 0}, {2, 2, 2, 1}};
  const EmojiSet set{KEYS, KEY_AT, G, 2, DATA, 2, 1, 2};
  const std::vector<Px> got = pixels_of(set, G[1]);
  CHECK(got.size() == 3);
  if (got.size() == 3) {
    CHECK(got[0].x == 0 && got[0].y == 0 && got[0].color == 0xF800 && got[0].alpha == 3 && got[0].max == 3);
    CHECK(got[1].x == 0 && got[1].y == 1 && got[1].color == 0x001F && got[1].alpha == 1);
    CHECK(got[2].x == 1 && got[2].y == 1 && got[2].color == 0x001F && got[2].alpha == 3);
  }
}

static void test_one_color() {
  // 1x2, one color, both solid: the index byte comes after the alpha.
  static const uint8_t DATA[] = {0x07, 0xE0, 0xF0, 0x00};
  static const EmojiGlyph G[] = {{1, 2, 1, 0}};
  const EmojiSet set{KEYS, KEY_AT, G, 1, DATA, 2, 1, 2};
  const std::vector<Px> got = pixels_of(set, G[0]);
  CHECK(got.size() == 2);
  if (got.size() == 2)
    CHECK(got[0].color == 0x07E0 && got[1].color == 0x07E0 && got[1].y == 1);
}

static void test_index_after_one_bit_of_alpha() {
  // 1x1, sharp: one bit of alpha still takes a whole byte before the index.
  static const uint8_t DATA[] = {0x07, 0xE0, 0x80, 0x00};
  static const EmojiGlyph G[] = {{1, 1, 1, 0}};
  const EmojiSet set{KEYS, KEY_AT, G, 1, DATA, 1, 1, 1};
  const std::vector<Px> got = pixels_of(set, G[0]);
  CHECK(got.size() == 1);
  if (got.size() == 1)
    CHECK(got[0].color == 0x07E0 && got[0].alpha == 1 && got[0].max == 1);
}

static void test_mask_pixels() {
  // 3x3 with 1-bit alpha: 0 1 0 / 1 1 1 / 0 1 1. The ninth pixel is in the
  // second byte. Its pad bits are set; they are not pixels.
  static const uint8_t MASK[] = {0x5D, 0xFF};
  static const EmojiGlyph M[] = {{3, 3, 0, 0}};
  const EmojiSet mono{KEYS, KEY_AT, M, 1, MASK, 1, 1, 3};
  const std::vector<Px> got = pixels_of(mono, M[0]);
  CHECK(got.size() == 6);
  if (got.size() == 6) {
    CHECK(got[0].x == 1 && got[0].y == 0 && got[0].color == -1 && got[0].alpha == 1 && got[0].max == 1);
    CHECK(got[1].x == 0 && got[1].y == 1);
    CHECK(got[3].x == 2 && got[3].y == 1);
    CHECK(got[4].x == 1 && got[4].y == 2);
    CHECK(got[5].x == 2 && got[5].y == 2);
  }
}

static void test_scaled() {
  CHECK(emoji_scaled(18, 14, 18) == 14);
  CHECK(emoji_scaled(18, 18, 18) == 18);
  CHECK(emoji_scaled(18, 20, 18) == 18);  // Never larger.
  CHECK(emoji_scaled(20, 14, 18) == 16);  // 15.6 rounds up.
  CHECK(emoji_scaled(22, 14, 18) == 17);  // 17.1 rounds down.
  CHECK(emoji_scaled(1, 1, 18) == 1);     // At least one pixel.
}

static std::vector<Px> shrunk_of(const EmojiSet &set, const EmojiGlyph &g, int tw, int th) {
  std::vector<Px> got;
  emoji_pixels_shrunk(set, g, tw, th, [&](int x, int y, int c, int a, int m) { got.push_back({x, y, c, a, m}); });
  return got;
}

static void test_shrink_averages_colors() {
  // 2x2 red, blue / blue, red, all solid, to one pixel: half of each.
  static const uint8_t DATA[] = {0xF8, 0x00, 0x00, 0x1F, 0xFF, 0x01, 0x10};
  static const EmojiGlyph G[] = {{2, 2, 2, 0}};
  const EmojiSet set{KEYS, KEY_AT, G, 1, DATA, 2, 1, 2};
  const std::vector<Px> got = shrunk_of(set, G[0], 1, 1);
  CHECK(got.size() == 1);
  if (got.size() == 1)
    CHECK(got[0].x == 0 && got[0].y == 0 && got[0].color == (127 << 16 | 127) && got[0].alpha == 255 &&
          got[0].max == 255);
}

static void test_shrink_weighs_color_by_alpha() {
  // Solid green beside a clear pixel: green, half covered. Green is the
  // middle bits of RGB565.
  static const uint8_t DATA[] = {0x07, 0xE0, 0xC0, 0x00};
  static const EmojiGlyph G[] = {{2, 1, 1, 0}};
  const EmojiSet set{KEYS, KEY_AT, G, 1, DATA, 2, 1, 2};
  const std::vector<Px> got = shrunk_of(set, G[0], 1, 1);
  CHECK(got.size() == 1);
  if (got.size() == 1)
    CHECK(got[0].color == 255 << 8 && got[0].alpha == 127);
}

static void test_shrink_covers_parts_of_pixels() {
  // A 3x1 mask, solid, solid, clear, to 2x1. The first new pixel covers the
  // first old one and half the second: all solid. The second covers half
  // the second and the clear one: a third.
  static const uint8_t MASK[] = {0xF0};
  static const EmojiGlyph M[] = {{3, 1, 0, 0}};
  const EmojiSet set{KEYS, KEY_AT, M, 1, MASK, 2, 1, 3};
  const std::vector<Px> got = shrunk_of(set, M[0], 2, 1);
  CHECK(got.size() == 2);
  if (got.size() == 2) {
    CHECK(got[0].x == 0 && got[0].color == -1 && got[0].alpha == 255);
    CHECK(got[1].x == 1 && got[1].y == 0 && got[1].color == -1 && got[1].alpha == 85);
  }
}

static void test_shrink_covers_parts_of_rows() {
  // The same down a 1x3 mask, to 1x2.
  static const uint8_t MASK[] = {0xF0};
  static const EmojiGlyph M[] = {{1, 3, 0, 0}};
  const EmojiSet set{KEYS, KEY_AT, M, 1, MASK, 2, 1, 3};
  const std::vector<Px> got = shrunk_of(set, M[0], 1, 2);
  CHECK(got.size() == 2);
  if (got.size() == 2) {
    CHECK(got[0].y == 0 && got[0].alpha == 255);
    CHECK(got[1].x == 0 && got[1].y == 1 && got[1].alpha == 85);
  }
}

static void test_shrink_a_faint_pixel_keeps_its_color() {
  // Faint blue (alpha 1 of 3) beside a clear pixel, to one pixel: pure
  // blue, so the sums start at nothing.
  static const uint8_t DATA[] = {0x00, 0x1F, 0x40, 0x00};
  static const EmojiGlyph G[] = {{2, 1, 1, 0}};
  const EmojiSet set{KEYS, KEY_AT, G, 1, DATA, 2, 1, 2};
  const std::vector<Px> got = shrunk_of(set, G[0], 1, 1);
  CHECK(got.size() == 1);
  if (got.size() == 1)
    CHECK(got[0].color == 255 && got[0].alpha == 42);
}

static void test_shrink_leaves_clear_out() {
  // A 2x4 mask, clear on top, solid below, to 1x2: only the bottom pixel.
  static const uint8_t MASK[] = {0x00, 0xFF};
  static const EmojiGlyph M[] = {{2, 4, 0, 0}};
  const EmojiSet set{KEYS, KEY_AT, M, 1, MASK, 2, 1, 4};
  const std::vector<Px> got = shrunk_of(set, M[0], 1, 2);
  CHECK(got.size() == 1);
  if (got.size() == 1)
    CHECK(got[0].x == 0 && got[0].y == 1 && got[0].alpha == 255);
}

int main() {
  test_find_every_key();
  test_find_misses();
  test_find_in_a_one_key_set();
  test_utf8();
  test_plain_text();
  test_single_emoji();
  test_sequences();
  test_skin_tones();
  test_fallbacks();
  test_parts_never_print();
  test_without_a_set();
  test_broken_utf8();
  test_pixels();
  test_one_color();
  test_index_after_one_bit_of_alpha();
  test_mask_pixels();
  test_scaled();
  test_shrink_averages_colors();
  test_shrink_weighs_color_by_alpha();
  test_shrink_covers_parts_of_pixels();
  test_shrink_covers_parts_of_rows();
  test_shrink_a_faint_pixel_keeps_its_color();
  test_shrink_leaves_clear_out();
  if (failures == 0)
    std::printf("ok\n");
  return failures == 0 ? 0 : 1;
}
