"""Where each emoji style's pictures come from, fetched once and cached.

Each function returns {sequence: open}, where open() gives the picture as
an RGBA image. The files sit in <cache>/<style>/ after the first build, so
later builds need no network.

- noto_color and twemoji: the 64 px pictures of the npm packages
  emoji-datasource-google and emoji-datasource-twitter, one download each.
  The pictures are Noto Color Emoji (Apache 2.0) and Twemoji (CC-BY 4.0:
  credit Twitter, Inc and other contributors where the device is shown).
- noto_mono: Noto Emoji, the one-color font, from github.com/google/fonts
  at a commit, drawn here code point by code point. OFL. It has no joined
  emoji.

VERSIONS pins each style. A version picks the npm release, or the commit.
"""

from __future__ import annotations

import re
import shutil
import tarfile
from collections.abc import Callable
from functools import partial
from pathlib import Path

import requests
from PIL import Image

from . import opentype

VERSIONS = {
    "none": "",
    "noto_color": "16.0.0",
    "twemoji": "16.0.0",
    "noto_mono": "8b0a1d0f5983c89bc2b93f1b5fb55f9e252744b5",
}
DATASOURCE = "https://registry.npmjs.org/emoji-datasource-{set}/-/emoji-datasource-{set}-{version}.tgz"
NOTO_MONO = "https://raw.githubusercontent.com/google/fonts/{version}/ofl/notoemoji/NotoEmoji%5Bwght%5D.ttf"
TIMEOUT = 60

Opener = Callable[[], Image.Image]


def _get(url: str) -> bytes:
    reply = requests.get(url, timeout=TIMEOUT)
    reply.raise_for_status()
    return reply.content


def _open(path: Path) -> Image.Image:
    with Image.open(path) as img:
        return img.convert("RGBA")


def _unpack_pictures(url: str, member: re.Pattern, folder: Path) -> None:
    """Streams the npm tarball at url and keeps the files whose path
    matches `member`, by their base name. Done when `folder` exists."""
    if folder.exists():
        return
    tmp = folder.with_name(folder.name + ".part")
    shutil.rmtree(tmp, ignore_errors=True)
    tmp.mkdir(parents=True)
    with requests.get(url, stream=True, timeout=TIMEOUT) as reply:
        reply.raise_for_status()
        reply.raw.decode_content = True  # pragma: no mutate (npm sends the tarball as is)
        with tarfile.open(fileobj=reply.raw, mode="r|gz") as tar:
            for info in tar:
                if info.isfile() and member.fullmatch(info.name):
                    data = tar.extractfile(info).read()
                    (tmp / Path(info.name).name).write_bytes(data)
    tmp.replace(folder)


def datasource(cache: Path, style: str, set_name: str, version: str) -> dict[tuple[int, ...], Opener]:
    """The pictures of one emoji-datasource package, by sequence."""
    folder = cache / style / version
    url = DATASOURCE.format(set=set_name, version=version)
    _unpack_pictures(url, re.compile(rf"package/img/{set_name}/64/[0-9a-f-]+\.png"), folder)
    out: dict[tuple[int, ...], Opener] = {}
    for path in folder.glob("*.png"):
        seq = tuple(int(h, 16) for h in path.stem.split("-"))
        out[seq] = partial(_open, path)
    return out


def _noto_mono_font(cache: Path, version: str) -> Path:
    path = cache / "noto_mono" / version / "NotoEmoji.ttf"
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(_get(NOTO_MONO.format(version=version)))
    return path


def _mono_glyph(face, glyph: int) -> Image.Image:
    import freetype  # noqa: PLC0415  ESPHome's font component brings it.

    face.load_glyph(glyph, freetype.FT_LOAD_RENDER | freetype.FT_LOAD_TARGET_NORMAL)
    g = face.glyph
    b = g.bitmap
    size = face.size.y_ppem
    img = Image.new("RGBA", (max(1, g.advance.x >> 6), size), (255, 255, 255, 0))
    if b.buffer:
        mask = Image.frombytes("L", (b.width, b.rows), bytes(b.buffer), "raw", "L", b.pitch)
        top = (face.size.ascender >> 6) - g.bitmap_top
        white = Image.new("RGBA", mask.size, "white")  # pragma: no mutate (color names ignore case)
        img.paste(white, (g.bitmap_left, top), mask)
    return img


def noto_mono(cache: Path, size: int, version: str, weight: int = 500) -> dict[tuple[int, ...], Opener]:
    """Noto Emoji drawn at `size` pixels: white on clear, so fit() keeps it as is.
    Joined emoji are the font's ligatures, keyed by their code points with
    tones and selectors as the font has them; pick() folds those."""
    import freetype  # noqa: PLC0415

    path = _noto_mono_font(cache, version)
    face = freetype.Face(str(path))
    face.set_var_design_coords((weight,))
    face.set_pixel_sizes(0, size)
    out: dict[tuple[int, ...], Opener] = {}
    code_point: dict[int, int] = {}  # glyph -> its first code point
    for cp, glyph in face.get_chars():
        code_point.setdefault(glyph, cp)
        if cp >= 0xA0 and cp not in (0x200D, 0x20E3) and not 0xE0000 <= cp <= 0xE007F:
            out[(cp,)] = partial(_mono_glyph, face, glyph)
    for parts, joined in opentype.ligatures(path.read_bytes()):
        if all(g in code_point for g in parts):
            out.setdefault(tuple(code_point[g] for g in parts), partial(_mono_glyph, face, joined))
    return out


def sources(style: str, cache: Path, size: int, version: str) -> dict[tuple[int, ...], Opener]:
    if style == "noto_color":
        return datasource(cache, style, "google", version)
    if style == "twemoji":
        return datasource(cache, style, "twitter", version)
    if style == "noto_mono":
        return noto_mono(cache, size, version)
    return {}
