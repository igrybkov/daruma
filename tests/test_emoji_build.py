"""Host tests of the emoji build (daruma_text/emoji_build.py): which picture
each emoji gets, and the bytes daruma/emoji.h reads.

uv run pytest tests/test_emoji_build.py
"""

import unittest

import esphome_components  # noqa: F401
from esphome.components.daruma_text import emoji_build as eb
from PIL import Image

WAVE = 0x1F44B
LIGHT, MEDIUM = 0x1F3FB, 0x1F3FD
MAN, LAPTOP, ZWJ = 0x1F468, 0x1F4BB, 0x200D


def square(color=(255, 0, 0, 255), size=8):
    return Image.new("RGBA", (size, size), color)


class Keys(unittest.TestCase):
    def test_tones_are_the_five_modifiers(self):
        self.assertTrue(eb.is_tone(0x1F3FB))
        self.assertTrue(eb.is_tone(0x1F3FF))
        self.assertFalse(eb.is_tone(0x1F3FA))
        self.assertFalse(eb.is_tone(0x1F400))

    def test_keys_drop_selectors_and_tones(self):
        self.assertEqual(eb.key_of([0x2764, 0xFE0F]), (0x2764,))
        self.assertEqual(eb.key_of([0x2764, 0xFE0E]), (0x2764,))
        self.assertEqual(eb.key_of([MAN, MEDIUM, ZWJ, LAPTOP]), (MAN, ZWJ, LAPTOP))
        self.assertEqual(eb.key_of([LIGHT]), ())


class Pick(unittest.TestCase):
    SOURCES = {
        (WAVE,): "plain",
        (WAVE, LIGHT): "light",
        (WAVE, MEDIUM): "medium",
        (MAN, LIGHT, ZWJ, LAPTOP): "coder light",
        (MAN, ZWJ, LAPTOP): "coder",
        (MAN, LIGHT, ZWJ, MAN, MEDIUM): "mixed",
        (LIGHT,): "tone alone",
    }

    def test_no_tone_takes_the_plain_one(self):
        got = eb.pick(self.SOURCES, None)
        self.assertEqual(got[(WAVE,)], "plain")
        self.assertEqual(got[(MAN, ZWJ, LAPTOP)], "coder")

    def test_a_tone_takes_its_own_look(self):
        got = eb.pick(self.SOURCES, LIGHT)
        self.assertEqual(got[(WAVE,)], "light")
        self.assertEqual(got[(MAN, ZWJ, LAPTOP)], "coder light")

    def test_a_tone_the_set_lacks_falls_back_to_plain(self):
        got = eb.pick(self.SOURCES, 0x1F3FF)
        self.assertEqual(got[(WAVE,)], "plain")

    def test_a_lone_tone_first_skips_only_itself(self):
        got = eb.pick({(LIGHT,): "tone", (WAVE,): "plain", (WAVE, MEDIUM): "medium"}, None)
        self.assertEqual(got, {(WAVE,): "plain"})

    def test_the_first_of_two_equal_looks_wins(self):
        got = eb.pick({(0x2764,): "first", (0x2764, 0xFE0F): "second"}, None)
        self.assertEqual(got, {(0x2764,): "first"})

    def test_mixed_tones_and_lone_tones_are_left_out(self):
        for tone in (None, LIGHT):
            got = eb.pick(self.SOURCES, tone)
            self.assertNotIn((MAN, ZWJ, MAN), got)
            self.assertNotIn((), got)


class Fit(unittest.TestCase):
    def test_scaled_to_the_size(self):
        self.assertEqual(eb.fit(square(size=72), 18).size, (18, 18))

    def test_a_wide_picture_is_centered_up_and_down(self):
        img = eb.fit(Image.new("RGBA", (36, 18), (0, 0, 255, 255)), 18)
        self.assertEqual(img.size, (18, 18))
        self.assertEqual(img.getpixel((5, 0))[3], 0)
        self.assertEqual(img.getpixel((5, 9))[3], 255)

    def test_a_thin_column_stays_one_pixel_wide(self):
        self.assertEqual(eb.fit(Image.new("RGBA", (1, 72), (255, 255, 255, 255)), 18).size, (1, 18))

    def test_scaled_with_lanczos(self):
        img = Image.new("RGBA", (8, 8), (0, 0, 0, 255))
        img.paste((255, 255, 255, 255), (0, 0, 3, 8))
        expected = img.resize((4, 4), Image.Resampling.LANCZOS)
        self.assertEqual(eb.fit(img, 4).tobytes(), expected.tobytes())

    def test_a_thin_line_keeps_one_row(self):
        img = eb.fit(Image.new("RGBA", (72, 1), (255, 255, 255, 255)), 18)
        rows = [y for y in range(img.height) if img.getpixel((0, y))[3]]
        self.assertEqual(rows, [8])

    def test_empty_columns_are_cut(self):
        img = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
        img.paste(square(size=4), (6, 6))
        self.assertEqual(eb.fit(img, 16).size, (4, 16))


class Encode(unittest.TestCase):
    def test_a_mask_holds_only_alpha(self):
        img = Image.new("RGBA", (3, 1), (255, 255, 255, 0))
        img.putpixel((0, 0), (255, 255, 255, 255))
        img.putpixel((2, 0), (255, 255, 255, 200))
        g = eb.encode(img, 1, mask=True)
        self.assertEqual((g.width, g.height, g.colors), (3, 1, 0))
        self.assertEqual(g.data, [0b10100000])

    def test_sharp_edges_split_a_picture_at_half(self):
        img = Image.new("RGBA", (2, 1), (255, 0, 0, 127))
        img.putpixel((1, 0), (255, 0, 0, 128))
        self.assertEqual(eb.encode(img, 1).data[2:3], [0b01000000])

    def test_sharp_edges_keep_a_masks_faint_strokes(self):
        img = Image.new("RGBA", (2, 1), (255, 255, 255, 79))
        img.putpixel((1, 0), (255, 255, 255, 80))
        self.assertEqual(eb.encode(img, 1, mask=True).data, [0b01000000])

    def test_soft_edges_round_to_the_nearest_level(self):
        img = Image.new("RGBA", (1, 1), (255, 255, 255, 213))
        self.assertEqual(eb.encode(img, 2, mask=True).data, [0b11000000])

    def test_a_clear_picture_has_one_color_and_no_pixels(self):
        g = eb.encode(Image.new("RGBA", (3, 1), (0, 0, 0, 0)), 1)
        self.assertEqual(g.colors, 1)
        self.assertEqual(g.data, [0, 0, 0])

    def test_soft_edges_keep_four_levels(self):
        img = Image.new("RGBA", (4, 1), (255, 255, 255, 0))
        for x, a in enumerate((0, 85, 170, 255)):
            img.putpixel((x, 0), (255, 255, 255, a))
        self.assertEqual(eb.encode(img, 2, mask=True).data, [0b00011011])

    def test_colors_then_alpha_then_indices_of_shown_pixels(self):
        img = Image.new("RGBA", (3, 1), (0, 0, 0, 0))
        img.putpixel((0, 0), (255, 0, 0, 255))
        img.putpixel((2, 0), (0, 0, 255, 255))
        g = eb.encode(img, 1)
        self.assertEqual(g.colors, 2)
        palette = [g.data[0] << 8 | g.data[1], g.data[2] << 8 | g.data[3]]
        self.assertEqual(sorted(palette), [0x001F, 0xF800])
        self.assertEqual(g.data[4], 0b10100000)
        # The clear middle pixel has no index.
        red = palette.index(0xF800)
        self.assertEqual(g.data[5:], [red << 4 | (1 - red)])

    def test_each_pixel_takes_its_nearest_color_without_dithering(self):
        img = Image.new("RGBA", (8, 8))
        for x in range(8):
            for y in range(8):
                img.putpixel((x, y), (x * 32, y * 32, (x * y * 4) % 256, 255))
        g = eb.encode(img, 1)
        palette = [g.data[i] << 8 | g.data[i + 1] for i in range(0, g.colors * 2, 2)]
        packed = g.data[g.colors * 2 + 8 : g.colors * 2 + 8 + 32]  # After 64 bits of alpha.
        got = [palette[n] for b in packed for n in (b >> 4, b & 0xF)]
        rgb = img.convert("RGB")
        strip = Image.new("RGB", (64, 1))
        strip.putdata(list(rgb.get_flattened_data()))
        colors = strip.quantize(eb.MAX_COLORS)
        nearest = rgb.quantize(palette=colors, dither=Image.Dither.NONE)
        flat = colors.getpalette()
        expected = [eb.rgb565(*flat[i * 3 : i * 3 + 3]) for i in nearest.get_flattened_data()]
        self.assertEqual(got, expected)

    def test_at_most_sixteen_colors(self):
        img = Image.new("RGBA", (40, 1))
        for x in range(40):
            img.putpixel((x, 0), (x * 6, 255 - x * 6, x * 3, 255))
        self.assertLessEqual(eb.encode(img, 1).colors, eb.MAX_COLORS)


class Screen(unittest.TestCase):
    def test_full_color_stays(self):
        img = square((200, 40, 40, 255), 2)
        self.assertIs(eb.to_screen(img, "full"), img)

    def test_gray_screens_get_grays_and_keep_alpha(self):
        img = square((255, 255, 0, 100), 1)
        self.assertEqual(eb.to_screen(img, "gray4").getpixel((0, 0)), (255, 255, 255, 100))
        self.assertEqual(eb.to_screen(square((60, 0, 0, 255), 1), "mono").getpixel((0, 0)), (0, 0, 0, 255))


class Pack(unittest.TestCase):
    def test_sorted_by_key_with_offsets(self):
        glyphs = {
            (0x1F4BB,): eb.Glyph(1, 1, 0, [1]),
            (MAN, ZWJ, LAPTOP): eb.Glyph(2, 1, 0, [2, 3]),
            (MAN,): eb.Glyph(1, 1, 0, [4]),
        }
        p = eb.pack(glyphs)
        self.assertEqual(p.keys, [MAN, MAN, ZWJ, LAPTOP, 0x1F4BB])
        self.assertEqual(p.key_at, [0, 1, 4, 5])
        self.assertEqual(p.glyphs, [(1, 1, 0, 0), (2, 1, 0, 1), (1, 1, 0, 3)])
        self.assertEqual(p.data, [4, 2, 3, 1])
        self.assertEqual(p.max_len, 3)


class PackEmpty(unittest.TestCase):
    def test_no_emoji(self):
        p = eb.pack({})
        self.assertEqual((p.keys, p.key_at, p.glyphs, p.data, p.max_len), ([], [0], [], [], 0))


class Build(unittest.TestCase):
    SOURCES = {
        (0x1F345,): square,
        (0x2764, 0xFE0F): square,
        (WAVE,): square,
        (WAVE, MEDIUM): lambda: square((0, 255, 0, 255)),
    }

    def test_every_emoji(self):
        p = eb.build(self.SOURCES, 8, "sharp", "none")
        self.assertEqual(len(p.glyphs), 3)
        self.assertEqual(p.keys, [0x2764, 0x1F345, WAVE])

    def test_only_the_listed_ones(self):
        p = eb.build(self.SOURCES, 8, "sharp", "none", only={(0x1F345,)})
        self.assertEqual(p.keys, [0x1F345])

    def test_a_mask_has_no_colors(self):
        p = eb.build(self.SOURCES, 8, "sharp", "none", mask=True, only={(0x1F345,)})
        self.assertEqual(p.glyphs, [(8, 8, 0, 0)])
        self.assertEqual(p.data, [0xFF] * 8)

    def test_gray_screens_get_gray_pictures(self):
        p = eb.build(self.SOURCES, 8, "sharp", "none", only={(0x1F345,)}, mode="mono")
        self.assertEqual(p.data[:2], [0, 0])  # Red is dark: black.

    def test_the_tone_picks_the_picture(self):
        p = eb.build(self.SOURCES, 8, "sharp", "medium", only={(WAVE,)})
        self.assertEqual(p.data[:2], [0x07, 0xE0])  # Green in RGB565.


if __name__ == "__main__":
    unittest.main()
