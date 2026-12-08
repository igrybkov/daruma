#pragma once

// Emoji for text: the table the build makes, and how a text splits into
// plain runs and emoji. Plain C++, so host tests use it (tests/test_emoji.cpp).
// TextFont (text_font.h) draws with it.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Daruma {

// "No emoji": a piece of plain text, or a lookup that found nothing.
static constexpr int NO_EMOJI = -1;  // pragma: no mutate (any negative value means the same)

// One emoji picture. Pixels go row by row. `colors` 0 means a mask, drawn
// in the text's color. Otherwise the data starts with `colors` RGB565
// values. Then comes the alpha plane: EmojiSet::alpha_bits per pixel, 0
// clear, all ones solid, values between blend with the background. Then,
// unless it is a mask, a 4-bit palette index for each pixel that is not
// clear.
struct EmojiGlyph {
  uint8_t width;
  uint8_t height;
  uint8_t colors;
  uint32_t data;  // Offset into EmojiSet::data.
};

// Every emoji of one size, sorted by sequence. A sequence is its code
// points without variation selectors and skin tones (emoji_ignorable).
struct EmojiSet {
  const uint32_t *keys;      // All sequences, back to back.
  const uint32_t *key_at;    // count + 1 offsets into keys.
  const EmojiGlyph *glyphs;  // count of them, in the order of the keys.
  size_t count;
  const uint8_t *data;
  uint8_t alpha_bits;  // 1 (sharp edges) or 2 (soft).
  uint8_t max_len;     // The longest sequence.
  uint8_t size;        // The emoji size the set was built for, in pixels.

  // The index of the emoji with exactly this sequence, or NO_EMOJI.
  int find(const uint32_t *seq, size_t len) const {
    // The first key that does not sort before seq.
    size_t lo = 0, hi = this->count;
    while (lo != hi) {
      const size_t mid = lo + (hi - lo) / 2;  // pragma: no mutate (any middle finds it)
      if (this->key_before_(mid, seq, len))
        lo = mid + 1;
      else
        hi = mid;
    }
    return lo != this->count && this->key_is_(lo, seq, len) ? (int) lo : NO_EMOJI;
  }

 private:
  const uint32_t *key_(size_t i) const { return this->keys + this->key_at[i]; }
  const uint32_t *key_end_(size_t i) const { return this->keys + this->key_at[i + 1]; }
  bool key_before_(size_t i, const uint32_t *seq, size_t len) const {
    return std::lexicographical_compare(this->key_(i), this->key_end_(i), seq, seq + len);
  }
  bool key_is_(size_t i, const uint32_t *seq, size_t len) const {
    return std::equal(this->key_(i), this->key_end_(i), seq, seq + len);
  }
};

// Code points an emoji sequence may hold that pick a look but not the
// emoji: the variation selectors and the skin tones. Keys leave them out.
inline bool emoji_ignorable(uint32_t cp) { return cp == 0xFE0E || cp == 0xFE0F || (cp >= 0x1F3FB && cp <= 0x1F3FF); }

// Code points that never print on their own: joiner, keycap, selectors, tones.
inline bool emoji_part(uint32_t cp) { return emoji_ignorable(cp) || cp == 0x200D || cp == 0x20E3; }

// The length of a UTF-8 sequence from its first byte, or 0 for a byte
// that can't start one.
inline int utf8_length(uint8_t b) {
  if (b < 0x80)
    return 1;
  if ((b & 0xE0) == 0xC0)
    return 2;
  if ((b & 0xF0) == 0xE0)
    return 3;
  if ((b & 0xF8) == 0xF0)
    return 4;
  return 0;
}

// Reads one UTF-8 code point at text[*i] and moves *i past it. Returns 0
// for a broken sequence, and skips one byte.
inline uint32_t utf8_next(const std::string &text, size_t *i) {
  const uint8_t b = (uint8_t) text[*i];
  const int len = utf8_length(b);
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

// A piece of a text: bytes [begin, end) of plain text when emoji is
// NO_EMOJI, else the emoji with that index in the set.
struct TextPiece {
  size_t begin;
  size_t end;
  int emoji;
};

// One code point of a text and its bytes [begin, end). A broken byte is
// code point 0.
struct TextPoint {
  uint32_t cp;
  size_t begin;
  size_t end;
};

inline std::vector<TextPoint> text_points(const std::string &text) {
  std::vector<TextPoint> points;
  size_t i = 0;
  while (i < text.size()) {  // pragma: no mutate (one byte more reads the terminator: code point 0, dropped)
    const size_t begin = i;
    const uint32_t cp = utf8_next(text, &i);
    points.push_back({cp, begin, i});
  }
  return points;
}

// The longest emoji of the set that starts at points[i]: its index, and in
// *after the point past it and the ignorables that follow. NO_EMOJI for none.
inline int match_emoji(const EmojiSet &set, const std::vector<TextPoint> &points, size_t i, size_t *after) {
  std::vector<uint32_t> key;
  std::vector<size_t> next;  // After key[k]: the point past it and its ignorables.
  size_t j = i;
  while (j != points.size() && key.size() < set.max_len) {  // pragma: no mutate (a longer key is never in the set)
    key.push_back(points[j].cp);
    j++;
    while (j != points.size() && emoji_ignorable(points[j].cp))
      j++;
    next.push_back(j);
  }
  for (size_t len = key.size(); len != 0; len--) {
    const int found = set.find(key.data(), len);
    if (found != NO_EMOJI) {
      *after = next[len - 1];
      return found;
    }
  }
  return NO_EMOJI;
}

// Adds a point to the text, joined to the run before when they touch.
inline void add_text(std::vector<TextPiece> &out, const TextPoint &p) {
  if (!out.empty() && out.back().emoji == NO_EMOJI && out.back().end == p.begin)
    out.back().end = p.end;
  else
    out.push_back({p.begin, p.end, NO_EMOJI});
}

// Splits text into plain runs the font draws and emoji the set draws.
// Everything else is left out: code points neither has, and stray joiners,
// variation selectors and skin tones. The longest sequence in the set wins;
// one code point the font has stays text unless U+FE0F asks for the emoji.
// can_draw(cp) tells whether the font has a code point. set may be null.
template<typename CanDraw>
std::vector<TextPiece> split_text(const std::string &text, const EmojiSet *set, CanDraw can_draw) {
  const std::vector<TextPoint> points = text_points(text);
  const bool any = set != nullptr && set->count != 0;
  std::vector<TextPiece> out;
  size_t i = 0;
  while (i != points.size()) {
    const uint32_t cp = points[i].cp;
    const uint32_t after =
        i + 1 != points.size() ? points[i + 1].cp : 0;  // pragma: no mutate (only FE0F and 20E3 count)
    const bool drawable = can_draw(cp) && !emoji_part(cp);
    // Plain text, the common case, needs no lookup.
    const bool plain = drawable && after != 0xFE0F && after != 0x20E3;
    size_t past = i;
    const int found = plain || !any || emoji_ignorable(cp) ? NO_EMOJI : match_emoji(*set, points, i, &past);
    if (found != NO_EMOJI) {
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
  const uint8_t *palette = set.data + g.data;
  const uint8_t *alpha = palette + g.colors * 2;
  const size_t count = (size_t) g.width * g.height;
  const int bits = set.alpha_bits;
  const uint8_t *index = alpha + (count * bits + 7) / 8;
  const int max = (1 << bits) - 1;
  size_t shown = 0;
  for (size_t p = 0; p != count; p++) {
    const size_t bit = p * bits;
    const int a = (alpha[bit >> 3] >> (8 - bits - (bit & 7))) & max;
    if (a == 0)
      continue;
    int color = -1;
    if (g.colors != 0) {
      const int i = (index[shown >> 1] >> ((shown & 1) == 0 ? 4 : 0)) & 0xF;
      color = palette[i * 2] << 8 | palette[i * 2 + 1];
    }
    shown++;
    pixel((int) (p % g.width), (int) (p / g.width), color, a, max);
  }
}

// A glyph's width or height for a font that wants emoji of `size` from a set
// built for `built`: smaller in proportion, never larger, at least 1.
inline int emoji_scaled(int length, int size, int built) {
  if (size >= built)  // pragma: no mutate (at equal sizes the sum below gives length too)
    return length;
  return std::max(1, (length * size + built / 2) / built);
}

// One source pixel for shrinking: 8-bit color and alpha from 0 to max.
struct EmojiTexel {
  int r, g, b, a;
};

// How much the spans [a0, a1) and [b0, b1) overlap. The callers pass
// spans that do.
inline int span_overlap(int a0, int a1, int b0, int b1) { return std::min(a1, b1) - std::max(a0, b0); }

// One pixel of a w x h picture shrunk to tw x th: the source pixels under
// it, each weighted by the area it covers, color weighted by alpha too.
// Returns the sums; a is the coverage, out of max * w * h.
inline EmojiTexel shrunk_texel(const std::vector<EmojiTexel> &src, int w, int h, int tw, int th, int ox, int oy) {
  // In units where a source pixel is tw x th and a target pixel w x h.
  EmojiTexel sum{};
  for (int sy = oy * h / th; sy * th < (oy + 1) * h; sy++) {  // pragma: no mutate (<= adds a pixel of weight 0)
    const int wy = span_overlap(oy * h, (oy + 1) * h, sy * th, (sy + 1) * th);
    for (int sx = ox * w / tw; sx * tw < (ox + 1) * w; sx++) {  // pragma: no mutate (<= adds a pixel of weight 0)
      const EmojiTexel &t = src[sy * w + sx];
      const int weight = wy * span_overlap(ox * w, (ox + 1) * w, sx * tw, (sx + 1) * tw) * t.a;
      sum.r += t.r * weight;
      sum.g += t.g * weight;
      sum.b += t.b * weight;
      sum.a += weight;
    }
  }
  return sum;
}

// Calls pixel(x, y, rgb888, alpha, 255) for each pixel of the glyph shrunk
// to tw x th that is not clear. rgb888 is -1 for a mask.
template<typename Pixel>
void emoji_pixels_shrunk(const EmojiSet &set, const EmojiGlyph &g, int tw, int th, Pixel pixel) {
  const int w = g.width, h = g.height;
  std::vector<EmojiTexel> src((size_t) w * h);  // Clear.
  // A mask's color is -1, and nothing reads it.
  emoji_pixels(set, g, [&](int x, int y, int c, int a, int /*max*/) {
    src[(size_t) y * w + x] =
        EmojiTexel{((c >> 11) & 31) * 255 / 31, ((c >> 5) & 63) * 255 / 63, (c & 31) * 255 / 31, a};
  });
  const int full = ((1 << set.alpha_bits) - 1) * w * h;
  for (int oy = 0; oy != th; oy++) {
    for (int ox = 0; ox != tw; ox++) {
      const EmojiTexel s = shrunk_texel(src, w, h, tw, th, ox, oy);
      const int alpha = s.a * 255 / full;
      if (alpha == 0)
        continue;
      const int color = g.colors == 0 ? -1 : (s.r / s.a) << 16 | (s.g / s.a) << 8 | s.b / s.a;
      pixel(ox, oy, color, alpha, 255);
    }
  }
}

}  // namespace Daruma
