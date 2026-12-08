#pragma once

// Emoji for text: the table the build makes, and how a text splits into
// plain runs and emoji. Plain C++, so host tests use it (tests/test_emoji.cpp).
// TextFont (text_font.h) draws with it.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Daruma {

// One emoji picture. Pixels go row by row. `colors` 0 means a mask, drawn
// in the text's color. Otherwise the data starts with `colors` RGB565
// values, then a 4-bit palette index per pixel. Then comes the alpha plane:
// EmojiSet::alpha_bits per pixel, 0 clear, all ones solid, values between
// blend with the background.
struct EmojiGlyph {
  uint8_t width;
  uint8_t height;
  uint8_t colors;
  uint32_t data;  // Offset into EmojiSet::data.
};

// Every emoji of one size, sorted by sequence. A sequence is its code
// points without variation selectors and skin tones (emoji_key).
struct EmojiSet {
  const uint32_t *keys;      // All sequences, back to back.
  const uint32_t *key_at;    // count + 1 offsets into keys.
  const EmojiGlyph *glyphs;  // count of them, in the order of the keys.
  size_t count;
  const uint8_t *data;
  uint8_t alpha_bits;  // 1 (sharp edges) or 2 (soft).
  uint8_t max_len;     // The longest sequence.

  // The index of the emoji with exactly this sequence, or -1.
  int find(const uint32_t *seq, size_t len) const {
    size_t lo = 0, hi = this->count;
    while (lo < hi) {
      const size_t mid = (lo + hi) / 2;
      const int c = this->compare_(mid, seq, len);
      if (c == 0)
        return (int) mid;
      if (c < 0)
        lo = mid + 1;
      else
        hi = mid;
    }
    return -1;
  }

 private:
  // Key `i` against seq: below 0 when the key sorts first.
  int compare_(size_t i, const uint32_t *seq, size_t len) const {
    const uint32_t *k = this->keys + this->key_at[i];
    const size_t klen = this->key_at[i + 1] - this->key_at[i];
    for (size_t j = 0; j < klen && j < len; j++) {
      if (k[j] != seq[j])
        return k[j] < seq[j] ? -1 : 1;
    }
    return klen == len ? 0 : (klen < len ? -1 : 1);
  }
};

// Code points an emoji sequence may hold that pick a look but not the
// emoji: the variation selectors and the skin tones. Keys leave them out.
inline bool emoji_ignorable(uint32_t cp) { return cp == 0xFE0E || cp == 0xFE0F || (cp >= 0x1F3FB && cp <= 0x1F3FF); }

// Reads one UTF-8 code point at text[*i] and moves *i past it. Returns 0
// for a broken sequence, and skips one byte.
inline uint32_t utf8_next(const std::string &text, size_t *i) {
  const uint8_t b = (uint8_t) text[*i];
  int len = b < 0x80 ? 1 : (b >> 5) == 0x6 ? 2 : (b >> 4) == 0xE ? 3 : (b >> 3) == 0x1E ? 4 : 0;
  if (len == 0 || *i + len > text.size()) {
    *i += 1;
    return 0;
  }
  uint32_t cp = len == 1 ? b : b & (0x7F >> len);
  for (int k = 1; k < len; k++) {
    const uint8_t c = (uint8_t) text[*i + k];
    if ((c & 0xC0) != 0x80) {
      *i += 1;
      return 0;
    }
    cp = (cp << 6) | (c & 0x3F);
  }
  *i += len;
  return cp;
}

// A piece of a text: bytes [begin, end) of plain text when emoji is -1,
// else the emoji with that index in the set.
struct TextPiece {
  size_t begin;
  size_t end;
  int emoji;
};

// One code point of a text and its bytes [begin, end).
struct TextPoint {
  uint32_t cp;
  size_t begin;
  size_t end;
};

inline std::vector<TextPoint> text_points(const std::string &text) {
  std::vector<TextPoint> points;
  for (size_t i = 0; i < text.size();) {
    const size_t begin = i;
    const uint32_t cp = utf8_next(text, &i);
    if (cp != 0)
      points.push_back({cp, begin, i});
  }
  return points;
}

// The longest emoji of the set that starts at points[i]: its index, and in
// *after the point past it and the ignorables that follow. -1 for none.
inline int match_emoji(const EmojiSet &set, const std::vector<TextPoint> &points, size_t i, size_t *after) {
  uint32_t key[16];
  size_t next[16];
  size_t len = 0;
  const size_t most = set.max_len < 16 ? set.max_len : 16;
  for (size_t j = i; j < points.size() && len < most; len++) {
    key[len] = points[j].cp;
    j++;
    while (j < points.size() && emoji_ignorable(points[j].cp))
      j++;
    next[len] = j;
  }
  for (; len > 0; len--) {
    const int found = set.find(key, len);
    if (found >= 0) {
      *after = next[len - 1];
      return found;
    }
  }
  return -1;
}

// Code points that never print on their own: joiner, keycap, selectors, tones.
inline bool emoji_part(uint32_t cp) { return emoji_ignorable(cp) || cp == 0x200D || cp == 0x20E3; }

// Adds a point to the text, joined to the run before when they touch.
inline void add_text(std::vector<TextPiece> &out, const TextPoint &p) {
  if (!out.empty() && out.back().emoji < 0 && out.back().end == p.begin)
    out.back().end = p.end;
  else
    out.push_back({p.begin, p.end, -1});
}

// Splits text into plain runs the font draws and emoji the set draws.
// Everything else is left out: code points neither has, and stray joiners,
// variation selectors and skin tones. The longest sequence in the set wins;
// one code point the font has stays text unless U+FE0F asks for the emoji.
// can_draw(cp) tells whether the font has a code point. set may be null.
template<typename CanDraw>
std::vector<TextPiece> split_text(const std::string &text, const EmojiSet *set, CanDraw can_draw) {
  const std::vector<TextPoint> points = text_points(text);
  const bool any = set != nullptr && set->count > 0;
  std::vector<TextPiece> out;
  size_t i = 0;
  while (i < points.size()) {
    const uint32_t cp = points[i].cp;
    const uint32_t after = i + 1 < points.size() ? points[i + 1].cp : 0;
    const bool drawable = can_draw(cp) && !emoji_part(cp);
    // Plain text, the common case, needs no lookup.
    const bool plain = drawable && after != 0xFE0F && after != 0x20E3;
    size_t past = i;
    const int found = plain || !any || emoji_ignorable(cp) ? -1 : match_emoji(*set, points, i, &past);
    if (found >= 0) {
      out.push_back({points[i].begin, points[past - 1].end, found});
      i = past;
      continue;
    }
    if (drawable)
      add_text(out, points[i]);
    i++;
  }
  return out;
}

// Calls pixel(x, y, rgb565, alpha, max) for each pixel of the glyph that is
// not clear. alpha runs from 1 to max (solid). rgb565 is -1 for a mask.
template<typename Pixel> void emoji_pixels(const EmojiSet &set, const EmojiGlyph &g, Pixel pixel) {
  const uint8_t *at = set.data + g.data;
  const uint8_t *palette = at;
  const uint8_t *index = palette + g.colors * 2;
  const size_t count = (size_t) g.width * g.height;
  const uint8_t *alpha = index + (g.colors > 0 ? (count + 1) / 2 : 0);
  const int bits = set.alpha_bits;
  const int max = (1 << bits) - 1;
  for (size_t p = 0; p < count; p++) {
    const size_t bit = p * bits;
    const int a = (alpha[bit / 8] >> (8 - bits - bit % 8)) & max;
    if (a == 0)
      continue;
    int color = -1;
    if (g.colors > 0) {
      const int i = (index[p / 2] >> (p % 2 == 0 ? 4 : 0)) & 0xF;
      color = palette[i * 2] << 8 | palette[i * 2 + 1];
    }
    pixel((int) (p % g.width), (int) (p / g.width), color, a, max);
  }
}

}  // namespace Daruma
