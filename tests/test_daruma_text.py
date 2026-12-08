"""Host tests of the text font's build side: daruma_text/__init__.py (the
cache and the C++ it writes) and emoji_sources.py (fetching pictures). No
network: requests and freetype are stand-ins.

uv run pytest tests/test_daruma_text.py
"""

import asyncio
import hashlib
import io
import json
import os
import sys
import tarfile
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

import esphome_components  # noqa: F401
from esphome.components import daruma_text as dt
from esphome.components.daruma_text import emoji_build as eb
from esphome.components.daruma_text import emoji_sources as es
from esphome.components.daruma_text import opentype as ot
from esphome.core import CORE, EsphomeError
from PIL import Image

TOMATO = (0x1F345,)


class FakeId:
    def __init__(self, name):
        self.id = name

    def __str__(self):
        return self.id


def png_bytes(color=(255, 0, 0, 255), size=4) -> bytes:
    out = io.BytesIO()
    Image.new("RGBA", (size, size), color).save(out, "PNG")
    return out.getvalue()


class Temp(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name)


class FontSize(unittest.TestCase):
    def test_the_font_entry_with_this_id(self):
        fonts = [{"id": FakeId("a"), "size": 13}, {"id": FakeId("b"), "size": 17}]
        with mock.patch.object(CORE, "config", {"font": fonts}):
            self.assertEqual(dt._font_size(FakeId("b")), 17)

    def test_twenty_without_a_size_or_an_entry(self):
        with mock.patch.object(CORE, "config", {"font": [{"id": FakeId("a")}]}):
            self.assertEqual(dt._font_size(FakeId("a")), 20)
            self.assertEqual(dt._font_size(FakeId("z")), 20)
        with mock.patch.object(CORE, "config", {}):
            self.assertEqual(dt._font_size(FakeId("a")), 20)


class Cache(Temp):
    def test_under_the_data_folder(self):
        with mock.patch.dict(os.environ, {"ESPHOME_DATA_DIR": str(self.dir)}):
            self.assertEqual(dt._cache(), self.dir / "daruma_emoji")


class Built(Temp):
    CONFIG = {"emoji": "noto_color", "edges": "sharp", "skin_tone": "none"}

    def setUp(self):
        super().setUp()
        self.calls = []

        def sources(style, cache, size, version):
            self.calls.append((style, cache, size, version))
            return {
                TOMATO: lambda: Image.new("RGBA", (4, 4), (255, 0, 0, 255)),
                (0x2764, 0xFE0F): lambda: Image.new("RGBA", (4, 4), (0, 0, 255, 255)),
            }

        self.cache = self.dir / "deep" / "cache"
        self.enterContext(mock.patch.object(dt, "_cache", lambda: self.cache))
        self.enterContext(mock.patch.object(dt.sprite, "color_mode", lambda: "full"))
        self.enterContext(mock.patch.object(dt.emoji_sources, "sources", sources))

    def test_builds_once_then_reads_the_cache(self):
        first = dt._built(dict(self.CONFIG), 4)
        self.assertEqual(len(first.glyphs), 2)
        version = es.VERSIONS["noto_color"]
        self.assertEqual(self.calls, [("noto_color", self.cache, 4, version)])
        code = b"".join(Path(m.__file__).read_bytes() for m in (eb, es, ot))
        digest = hashlib.sha256(code + json.dumps([version, None, "full"]).encode()).hexdigest()[:16]
        saved = self.cache / "built" / f"noto_color-4-sharp-none-{digest}.json"
        self.assertTrue(saved.exists())
        again = dt._built(dict(self.CONFIG), 4)
        self.assertEqual(again, first)
        self.assertEqual(len(self.calls), 1)

    def test_a_version_goes_to_the_sources(self):
        dt._built({**self.CONFIG, "version": "15.1.2"}, 4)
        self.assertEqual(self.calls[0][3], "15.1.2")

    def test_the_options_name_the_cache_file(self):
        dt._built(dict(self.CONFIG), 4)
        dt._built({**self.CONFIG, "edges": "soft", "skin_tone": "dark"}, 6)
        dt._built({**self.CONFIG, "version": "1.0"}, 4)
        dt._built({**self.CONFIG, "glyphs": ["\U0001f345"]}, 4)
        names = sorted(p.name.rsplit("-", 1)[0] for p in (self.cache / "built").iterdir())
        self.assertEqual(names, ["noto_color-4-sharp-none"] * 3 + ["noto_color-6-soft-dark"])
        self.assertEqual(len(self.calls), 4)

    def test_glyphs_keep_only_those(self):
        packed = dt._built({**self.CONFIG, "glyphs": ["❤️"]}, 4)
        self.assertEqual(packed.keys, [0x2764])

    def test_a_glyph_the_style_lacks_fails(self):
        with self.assertRaises(EsphomeError) as raised:
            dt._built({**self.CONFIG, "glyphs": ["\U0001f345", "\U0001f600", "\U0001f601"]}, 4)
        version = es.VERSIONS["noto_color"]
        self.assertEqual(str(raised.exception), f"daruma_text: noto_color {version} has no \U0001f600, \U0001f601")

    def test_noto_mono_builds_masks(self):
        packed = dt._built({**self.CONFIG, "emoji": "noto_mono"}, 4)
        self.assertEqual({g[2] for g in packed.glyphs}, {0})

    def test_the_screen_mode_goes_into_the_pictures(self):
        with mock.patch.object(dt.sprite, "color_mode", lambda: "mono"):
            packed = dt._built({**self.CONFIG, "glyphs": ["\U0001f345"]}, 4)
        self.assertEqual(packed.data[:2], [0, 0])


class FakeCg:
    """The parts of esphome.codegen that to_code calls, recorded."""

    def __init__(self):
        self.globals, self.made = [], []

    @staticmethod
    def RawStatement(text):  # noqa: N802 - ESPHome's name
        return text

    @staticmethod
    def RawExpression(text):  # noqa: N802 - ESPHome's name
        return text

    def add_global(self, statement):
        self.globals.append(statement)

    async def get_variable(self, id_):
        return f"var:{id_}"

    def new_Pvariable(self, id_, *args):  # noqa: N802 - ESPHome's name
        self.made.append((str(id_), *args))


PACKED = eb.Packed(
    keys=[0x2764, 0x1F468, 0x200D, 0x1F4BB],
    key_at=[0, 1, 4],
    glyphs=[(2, 3, 1, 0), (4, 3, 0, 7)],
    data=[1, 2, 3],
    max_len=3,
)


def run_to_code(config, built=PACKED, sizes=None):
    fake = FakeCg()
    asked = []

    def fake_built(conf, size):
        assert conf is config
        asked.append(size)
        return built

    with (
        mock.patch.object(dt, "cg", fake),
        mock.patch.object(dt, "_built", fake_built),
        mock.patch.object(dt, "_font_size", lambda font_id: (sizes or {}).get(str(font_id), 17)),
    ):
        asyncio.run(dt.to_code(config))
    return fake, asked


def font(name, base, size=None):
    entry = {"id": FakeId(name), "font": FakeId(base)}
    if size is not None:
        entry["emoji_size"] = size
    return entry


class Defaults(unittest.TestCase):
    def test_noto_mono_with_sharp_edges_one_set_and_no_tone(self):
        conf = dt.CONFIG_SCHEMA({})
        self.assertEqual(
            (conf["emoji"], conf["edges"], conf["skin_tone"], conf["shrink"], conf["fonts"]),
            ("noto_mono", "sharp", "none", True, []),
        )


class ToCode(unittest.TestCase):
    def test_none_wraps_the_fonts_without_emoji(self):
        fonts = [font("font_small", "glyphs"), font("font_menu", "menu_glyphs")]
        fake, asked = run_to_code({"emoji": "none", "edges": "sharp", "shrink": True, "fonts": fonts})
        self.assertEqual(
            fake.made, [("font_small", "var:glyphs", "nullptr"), ("font_menu", "var:menu_glyphs", "nullptr")]
        )
        self.assertEqual(fake.globals, [])
        self.assertEqual(asked, [])

    def test_smaller_fonts_shrink_the_largest_set(self):
        conf = {
            "emoji": "noto_color",
            "edges": "soft",
            "shrink": True,
            "fonts": [font("c", "gc"), font("a", "ga", 18), font("b", "gb", 18)],
        }
        fake, asked = run_to_code(conf, sizes={"gc": 13})
        self.assertEqual(asked, [18])
        self.assertEqual(
            fake.made,
            [
                ("c", "var:gc", "&daruma_emoji_18", 14),
                ("a", "var:ga", "&daruma_emoji_18", 18),
                ("b", "var:gb", "&daruma_emoji_18", 18),
            ],
        )

    def test_without_shrink_fonts_of_one_size_share_a_set(self):
        conf = {
            "emoji": "noto_color",
            "edges": "soft",
            "shrink": False,
            "fonts": [font("a", "ga", 18), font("b", "gb", 18), font("c", "gc")],
        }
        fake, asked = run_to_code(conf, sizes={"gc": 13})
        self.assertEqual(asked, [18, 14])
        self.assertEqual(
            fake.made,
            [
                ("a", "var:ga", "&daruma_emoji_18", 18),
                ("b", "var:gb", "&daruma_emoji_18", 18),
                ("c", "var:gc", "&daruma_emoji_14", 14),
            ],
        )

    def test_the_set_in_cpp(self):
        fake, _ = run_to_code({"emoji": "twemoji", "edges": "soft", "shrink": True, "fonts": [font("a", "ga", 18)]})
        self.assertEqual(
            fake.globals,
            [
                "static const uint32_t daruma_emoji_18_keys[] = {10084,128104,8205,128187};",
                "static const uint32_t daruma_emoji_18_key_at[] = {0,1,4};",
                "static const Daruma::EmojiGlyph daruma_emoji_18_glyphs[] = {{2,3,1,0},{4,3,0,7}};",
                "static const uint8_t daruma_emoji_18_data[] = {1,2,3};",
                "static const Daruma::EmojiSet daruma_emoji_18{daruma_emoji_18_keys, daruma_emoji_18_key_at, "
                "daruma_emoji_18_glyphs, 2, daruma_emoji_18_data, 2, 3, 18};",
            ],
        )

    def test_sharp_edges_are_one_bit(self):
        fake, _ = run_to_code({"emoji": "noto_color", "edges": "sharp", "shrink": True, "fonts": [font("a", "ga", 18)]})
        self.assertTrue(fake.globals[-1].endswith("daruma_emoji_18_data, 1, 3, 18};"))

    def test_an_empty_set_still_compiles(self):
        empty = eb.Packed([], [0], [], [], 0)
        conf = {"emoji": "noto_color", "edges": "sharp", "shrink": True, "fonts": [font("a", "ga", 9)]}
        fake, _ = run_to_code(conf, built=empty)
        self.assertIn("static const uint32_t daruma_emoji_9_keys[] = {0};", fake.globals)
        self.assertIn("static const Daruma::EmojiGlyph daruma_emoji_9_glyphs[] = {{0,0,0,0}};", fake.globals)
        self.assertIn("static const uint8_t daruma_emoji_9_data[] = {0};", fake.globals)


class Stream(io.RawIOBase):
    """A body read once, front to back, as requests streams it."""

    def __init__(self, data: bytes):
        self.data = io.BytesIO(data)

    def readable(self):
        return True

    def readinto(self, buffer):
        chunk = self.data.read(len(buffer))
        buffer[: len(chunk)] = chunk
        return len(chunk)


class FakeReply:
    def __init__(self, content=b"", status=200):
        self.content = content
        self.status = status
        self.raw = Stream(content)

    def raise_for_status(self):
        if self.status != 200:
            raise es.requests.HTTPError(str(self.status))

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        return False


def tarball(files: dict[str, bytes]) -> bytes:
    out = io.BytesIO()
    with tarfile.open(fileobj=out, mode="w:gz") as tar:
        for name, data in files.items():
            info = tarfile.TarInfo(name)
            info.size = len(data)
            tar.addfile(info, io.BytesIO(data))
        tar.addfile(tarfile.TarInfo("package/img/google/64/dir"), None)
    return out.getvalue()


class Get(unittest.TestCase):
    def test_the_body(self):
        with mock.patch.object(es.requests, "get", return_value=FakeReply(b"hi")) as get:
            self.assertEqual(es._get("https://x"), b"hi")
        get.assert_called_once_with("https://x", timeout=es.TIMEOUT)

    def test_an_error_raises(self):
        with (
            mock.patch.object(es.requests, "get", return_value=FakeReply(status=404)),
            self.assertRaises(es.requests.HTTPError),
        ):
            es._get("https://x")


class Datasource(Temp):
    FILES = {
        "package/img/google/64/1f345.png": png_bytes(),
        "package/img/google/64/1f468-200d-1f4bb.png": png_bytes((0, 0, 255, 255)),
        "package/img/google/sheets/64.png": b"sheet",
        "package/img/twitter/64/1f345.png": b"other set",
        "package/emoji.json": b"[]",
    }

    def test_keeps_the_sets_pictures_by_sequence(self):
        urls = []

        def get(url, **kwargs):
            urls.append((url, kwargs))
            return FakeReply(tarball(self.FILES))

        with mock.patch.object(es.requests, "get", get):
            found = es.datasource(self.dir, "noto_color", "google", "16.0.0")
        self.assertEqual(
            urls,
            [
                (
                    "https://registry.npmjs.org/emoji-datasource-google/-/emoji-datasource-google-16.0.0.tgz",
                    {"stream": True, "timeout": es.TIMEOUT},
                )
            ],
        )
        self.assertEqual(set(found), {TOMATO, (0x1F468, 0x200D, 0x1F4BB)})
        folder = self.dir / "noto_color" / "16.0.0"
        self.assertEqual(sorted(p.name for p in folder.iterdir()), ["1f345.png", "1f468-200d-1f4bb.png"])
        img = found[TOMATO]()
        self.assertEqual((img.mode, img.getpixel((0, 0))), ("RGBA", (255, 0, 0, 255)))

    def test_a_palette_picture_opens_as_rgba(self):
        folder = self.dir / "twemoji" / "1.0"
        folder.mkdir(parents=True)
        Image.new("P", (2, 2)).save(folder / "2764.png")
        found = es.datasource(self.dir, "twemoji", "twitter", "1.0")
        self.assertEqual(found[(0x2764,)]().mode, "RGBA")

    def test_a_second_build_needs_no_network(self):
        folder = self.dir / "twemoji" / "1.0"
        folder.mkdir(parents=True)
        (folder / "2764.png").write_bytes(png_bytes())
        with mock.patch.object(es.requests, "get", side_effect=AssertionError("no network")):
            self.assertEqual(set(es.datasource(self.dir, "twemoji", "twitter", "1.0")), {(0x2764,)})

    def test_a_broken_download_leaves_no_folder(self):
        part = self.dir / "noto_color" / "2.0.part"
        part.mkdir(parents=True)
        (part / "old.png").write_bytes(b"old")
        with (
            mock.patch.object(es.requests, "get", return_value=FakeReply(status=500)),
            self.assertRaises(es.requests.HTTPError),
        ):
            es.datasource(self.dir, "noto_color", "google", "2.0")
        self.assertFalse((self.dir / "noto_color" / "2.0").exists())
        self.assertEqual(list(part.iterdir()), [])


class FakeFace:
    """freetype.Face for a font with a few code points: glyph i is CHARS[i].
    Each glyph is 2x2, solid on the diagonal, 6 pixels wide."""

    CHARS = (0x41, 0x9F, 0xA0, 0xA9, 0x200D, 0x20E3, 0x1F345, 0x1F3FB, 0xE0000, 0xE0020, 0xE007F, 0xE0080)

    def __init__(self, path):
        self.path = path
        self.coords = None
        self.size = types.SimpleNamespace(y_ppem=0, ascender=0)
        self.glyph = None
        self.loaded = []

    def set_var_design_coords(self, coords):
        self.coords = coords

    def set_pixel_sizes(self, width, height):
        self.pixel_sizes = (width, height)
        self.size.y_ppem = height
        self.size.ascender = (height - 2) << 6

    def get_chars(self):
        return [(cp, i) for i, cp in enumerate(self.CHARS)]

    def load_glyph(self, glyph, flags):
        self.loaded.append((glyph, flags))
        empty = glyph == self.CHARS.index(0xA9)
        # Rows padded to 4 bytes, as FreeType may pad them.
        bitmap = types.SimpleNamespace(
            width=0 if empty else 2,
            rows=0 if empty else 2,
            pitch=4,
            buffer=[] if empty else [255, 0, 9, 9, 0, 255, 9, 9],
        )
        self.glyph = types.SimpleNamespace(
            advance=types.SimpleNamespace(x=6 << 6), bitmap=bitmap, bitmap_left=1, bitmap_top=4
        )


class NotoMono(Temp):
    def setUp(self):
        super().setUp()
        self.faces = []

        def face(path):
            f = FakeFace(path)
            self.faces.append(f)
            return f

        self.ligatures = []
        self.read = []

        def ligatures(data):
            self.read.append(data)
            return self.ligatures

        self.enterContext(mock.patch.object(ot, "ligatures", ligatures))
        (self.dir / "f.ttf").write_bytes(b"font")
        fake = types.ModuleType("freetype")
        fake.Face = face
        fake.FT_LOAD_RENDER = 4
        fake.FT_LOAD_TARGET_NORMAL = 0
        self.enterContext(mock.patch.dict(sys.modules, {"freetype": fake}))

    def test_the_font_is_fetched_once_at_its_commit(self):
        with mock.patch.object(es, "_get", return_value=b"font") as get:
            path = es._noto_mono_font(self.dir, "abc")
            again = es._noto_mono_font(self.dir, "abc")
        self.assertEqual(path, self.dir / "noto_mono" / "abc" / "NotoEmoji.ttf")
        self.assertEqual(path, again)
        self.assertEqual(path.read_bytes(), b"font")
        get.assert_called_once_with(es.NOTO_MONO.format(version="abc"))

    def test_a_second_commit_beside_the_first(self):
        (self.dir / "noto_mono" / "abc").mkdir(parents=True)
        with mock.patch.object(es, "_get", return_value=b"font"):
            self.assertTrue(es._noto_mono_font(self.dir, "abc").exists())

    def font_at(self, cache, version):
        self.assertEqual((cache, version), (self.dir, "abc"))
        return self.dir / "f.ttf"

    def test_code_points_past_latin_without_joiners_and_tags(self):
        with mock.patch.object(es, "_noto_mono_font", self.font_at):
            found = es.noto_mono(self.dir, 10, "abc", weight=600)
        self.assertEqual(set(found), {(0xA0,), (0xA9,), (0x1F345,), (0x1F3FB,), (0xE0080,)})
        face = self.faces[0]
        self.assertEqual((face.path, face.coords, face.pixel_sizes), (str(self.dir / "f.ttf"), (600,), (0, 10)))

    def test_a_glyph_is_white_on_clear_at_its_place(self):
        with mock.patch.object(es, "_noto_mono_font", self.font_at):
            found = es.noto_mono(self.dir, 10, "abc")
        img = found[(0x1F345,)]()
        self.assertEqual((img.mode, img.size), ("RGBA", (6, 10)))
        # ascender 8, top 4: the bitmap's top row is row 4, from column 1.
        solid = {(x, y) for y in range(10) for x in range(6) if img.getpixel((x, y))[3]}
        self.assertEqual(solid, {(1, 4), (2, 5)})
        self.assertEqual(img.getpixel((1, 4)), (255, 255, 255, 255))
        self.assertEqual(self.faces[0].loaded[-1], (FakeFace.CHARS.index(0x1F345), 4))

    def test_joined_emoji_are_the_fonts_ligatures(self):
        g = FakeFace.CHARS.index
        self.ligatures = [
            ((g(0x1F345), g(0x200D), g(0x1F345)), 50),
            ((g(0x1F345), g(0x1F3FB)), 51),
            ((g(0x1F345), 99), 52),  # 99 has no code point: left out.
            ((g(0x1F345), g(0x200D), g(0x1F345)), 53),  # Seen before: the first stays.
        ]
        with mock.patch.object(es, "_noto_mono_font", self.font_at):
            found = es.noto_mono(self.dir, 10, "abc")
        self.assertEqual(self.read, [b"font"])
        self.assertEqual(found[(0x1F345, 0x200D, 0x1F345)].args[1], 50)
        self.assertEqual(found[(0x1F345, 0x1F3FB)].args[1], 51)
        self.assertEqual(len(found), 7)
        found[(0x1F345, 0x200D, 0x1F345)]()
        self.assertEqual(self.faces[0].loaded[-1], (50, 4))

    def test_a_glyph_takes_its_first_code_point(self):
        # Glyph 0 stands for "A" and, later, a second code point.
        self.ligatures = [((0, 0), 60)]
        with (
            mock.patch.object(FakeFace, "get_chars", lambda face: [(0x41, 0), (0x1F345, 6), (0x42, 0)]),
            mock.patch.object(es, "_noto_mono_font", self.font_at),
        ):
            found = es.noto_mono(self.dir, 10, "abc")
        self.assertEqual(set(found), {(0x1F345,), (0x41, 0x41)})

    def test_an_empty_glyph_is_clear(self):
        with mock.patch.object(es, "_noto_mono_font", return_value=self.dir / "f.ttf"):
            img = es.noto_mono(self.dir, 10, "abc")[(0xA9,)]()
        self.assertIsNone(img.getchannel("A").getbbox())

    def test_the_default_weight(self):
        with mock.patch.object(es, "_noto_mono_font", return_value=self.dir / "f.ttf"):
            es.noto_mono(self.dir, 10, "abc")
        self.assertEqual(self.faces[0].coords, (500,))


class Sources(unittest.TestCase):
    def test_each_style_goes_to_its_source(self):
        with (
            mock.patch.object(es, "datasource", lambda cache, style, name, version: (cache, style, name, version)),
            mock.patch.object(es, "noto_mono", lambda cache, size, version: (cache, "mono", size, version)),
        ):
            c = Path("c")
            self.assertEqual(es.sources("noto_color", c, 18, "1"), (c, "noto_color", "google", "1"))
            self.assertEqual(es.sources("twemoji", c, 18, "2"), (c, "twemoji", "twitter", "2"))
            self.assertEqual(es.sources("noto_mono", c, 18, "3"), (c, "mono", 18, "3"))
            self.assertEqual(es.sources("none", Path("c"), 18, ""), {})

    def test_every_style_has_a_pinned_version(self):
        self.assertEqual(set(es.VERSIONS), set(eb.STYLES))


if __name__ == "__main__":
    unittest.main()
