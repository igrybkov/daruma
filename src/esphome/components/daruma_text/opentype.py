"""The ligatures of an OpenType font: which glyphs join into which.

A joined emoji such as 👩‍💻 is a ligature in Noto Emoji's GSUB table.
FreeType draws glyphs but doesn't read that table, and an ESPHome
component can't bring a font library, so this reads it. Only what
ligatures need: the table directory, the lookup list, ligature lookups
(type 4), extension lookups (type 7) that hold them, and both coverage
formats. Spec: https://learn.microsoft.com/typography/opentype/spec/gsub
"""

from __future__ import annotations

import struct
from collections.abc import Iterator

LIGATURE = 4
EXTENSION = 7

Ligature = tuple[tuple[int, ...], int]  # component glyphs, the joined glyph


def _u16(data: bytes, at: int) -> int:
    return struct.unpack_from(">H", data, at)[0]


def _u32(data: bytes, at: int) -> int:
    return struct.unpack_from(">I", data, at)[0]  # pragma: no mutate (signed differs past 2 GB)


def _table(data: bytes, tag: bytes) -> int | None:
    """Where the table starts, from the table directory."""
    for i in range(_u16(data, 4)):
        record = 12 + 16 * i
        if data[record : record + 4] == tag:
            return _u32(data, record + 8)
    return None


def _coverage(data: bytes, at: int) -> list[int]:
    """The glyphs a coverage table lists, in coverage index order."""
    count = _u16(data, at + 2)
    if _u16(data, at) == 1:
        return [_u16(data, at + 4 + 2 * i) for i in range(count)]
    glyphs: list[int] = []
    for i in range(count):
        start, end = struct.unpack_from(">HH", data, at + 4 + 6 * i)
        glyphs += range(start, end + 1)
    return glyphs


def _ligature_subtable(data: bytes, at: int) -> Iterator[Ligature]:
    firsts = _coverage(data, at + _u16(data, at + 2))
    for k, first in enumerate(firsts):
        lig_set = at + _u16(data, at + 6 + 2 * k)
        for j in range(_u16(data, lig_set)):
            lig = lig_set + _u16(data, lig_set + 2 + 2 * j)
            glyph, count = struct.unpack_from(">HH", data, lig)
            rest = struct.unpack_from(f">{count - 1}H", data, lig + 4)
            yield (first, *rest), glyph


def _ligature_subtables(data: bytes, lookup: int) -> Iterator[int]:
    kind = _u16(data, lookup)
    for i in range(_u16(data, lookup + 4)):
        at = lookup + _u16(data, lookup + 6 + 2 * i)
        if kind == EXTENSION and _u16(data, at + 2) == LIGATURE:
            yield at + _u32(data, at + 4)
        elif kind == LIGATURE:
            yield at


def ligatures(data: bytes) -> list[Ligature]:
    """Every ligature in the font's GSUB table, in the table's order."""
    gsub = _table(data, b"GSUB")
    if gsub is None:
        return []
    lookups = gsub + _u16(data, gsub + 8)
    out: list[Ligature] = []
    for i in range(_u16(data, lookups)):
        for at in _ligature_subtables(data, lookups + _u16(data, lookups + 2 + 2 * i)):
            out += _ligature_subtable(data, at)
    return out
