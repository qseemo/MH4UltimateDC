import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))

import crs_patches  # noqa: E402
from recomp.analysis import Image  # noqa: E402


def make_cro(segments, patches=(), imports=()):
    """A minimal CRO: header, segment table, import patches, one import module."""
    d = bytearray(0x400)
    d[0x80:0x84] = b"CRO0"
    seg_off = 0x200
    struct.pack_into("<II", d, 0xC8, seg_off, len(segments))
    for i, (a, size, t) in enumerate(segments):
        struct.pack_into("<III", d, seg_off + 12 * i, a, size, t)
    p_off = 0x240
    struct.pack_into("<II", d, 0xF8, p_off, len(patches))
    for i, so in enumerate(patches):
        struct.pack_into("<IBBBBI", d, p_off + 12 * i, so, 2, 0, 0, 0, 0)
    m_off, name_off, a_off = 0x300, 0x340, 0x360
    d[name_off:name_off + 9] = b"|static|\0"
    struct.pack_into("<II", d, 0xF0, m_off, 1)
    struct.pack_into("<5I", d, m_off, name_off, 0, 0, a_off, len(imports))
    for j, so in enumerate(imports):
        struct.pack_into("<II", d, a_off + 8 * j, so, 0)
    return bytes(d)


def test_patched_words_and_imports(tmp_path):
    segs = [(0x100000, 0x1000, 0), (0x200000, 0x100, 1), (0x300000, 0x100, 2)]
    crs = tmp_path / "static.crs"
    crs.write_bytes(make_cro(segs, patches=[0 | (0x148 << 4), 2 | (0x10 << 4)]))
    cro = tmp_path / "mod.cro"
    # a Thumb function (bit 0 set), an ARM one, and data (segment 2): only the code counts
    cro.write_bytes(make_cro([(0, 0, 0)], imports=[0 | (0x21 << 4), 0 | (0x40 << 4), 2 | (0x8 << 4)]))
    patched, imports = tmp_path / "p.txt", tmp_path / "i.txt"
    assert crs_patches.main([str(crs), str(cro), "--patched", str(patched), "--imports", str(imports)]) == 0
    assert patched.read_text().split() == ["0x00100148", "0x00300010"]
    assert imports.read_text().splitlines() == ["0x00100020 thumb", "0x00100040 arm"]


def test_volatile_words_are_not_folded():
    code = struct.pack("<II", 0xE51FF004, 0x00B86110)   # ldr pc, [pc, #-4]; .word stub
    assert Image(code, 0x100000, 8).read32(0x100004) == 0x00B86110
    assert Image(code, 0x100000, 8, frozenset({0x100004})).read32(0x100004) is None
