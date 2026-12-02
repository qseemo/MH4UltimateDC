#!/usr/bin/env python3
"""List what the CRO loader changes in, or calls into, the static module (a game's code.bin).

Games built with CRO modules (MHXX: one per monster, the hunter's weapons, village, ...) ship
`static.crs` in RomFS: the static module's CRO header, with its segment table and its imports.

- `--patched FILE`: every word of the static module that the loader overwrites when a module
  is loaded (its import patches, R_ARM_ABS32). Words in .text are literals: a veneer
  `ldr pc, [pc, #-4]` or a function pointer that starts out pointing at an "unresolved" stub
  and gets the address of the symbol in the module. Give this file to `recompile.py
  --volatile` so the recompiled code reads them when it runs instead of folding the stub.
- `--imports FILE` (with CRO files): every address in the static module's .text that the CRO
  modules import anonymously (by segment offset), i.e. functions the modules call: give them
  to `recompile.py --extra` so those calls land on recompiled code.

CRO layout (3dbrew "CRO0"): header at 0x80; segment table at 0xC8 (offset, count; entries
offset/address, size, type); import patches at 0xF8 (offset, count; 12-byte entries: segment
offset `seg | off << 4`, type, last, resolved, pad, addend); import module table at 0xF0
(offset, count; entries name offset, indexed off/num, anonymous off/num); an anonymous import
is a segment offset in the exporting module and a relocation offset.
"""

from __future__ import annotations

import argparse
import struct
import sys

MAGIC = b"CRO0"


class Cro:
    def __init__(self, data: bytes):
        if data[0x80:0x84] != MAGIC:
            raise ValueError("not a CRO/CRS (no CRO0 at 0x80)")
        self.d = data
        off, n = self._u2(0xC8)
        self.segments = [struct.unpack_from("<III", data, off + 12 * i) for i in range(n)]

    def _u2(self, at: int) -> tuple[int, int]:
        return struct.unpack_from("<II", self.d, at)

    def address(self, seg_off: int) -> int | None:
        """Address of a segment offset (`segment | offset << 4`) in this module, as loaded:
        for the static module (CRS) a segment's "offset" field is its address."""
        seg, off = seg_off & 0xF, seg_off >> 4
        if seg >= len(self.segments):
            return None
        return self.segments[seg][0] + off

    def import_patches(self) -> list[int]:
        off, n = self._u2(0xF8)
        out = []
        for i in range(n):
            target = struct.unpack_from("<I", self.d, off + 12 * i)[0]
            a = self.address(target)
            if a is not None:
                out.append(a)
        return out

    def anonymous_imports(self, module: str) -> list[int]:
        """Segment offsets this module imports anonymously from `module`."""
        off, n = self._u2(0xF0)
        out = []
        for i in range(n):
            name_off, _io, _in, aoff, anum = struct.unpack_from("<5I", self.d, off + 20 * i)
            name = self.d[name_off:self.d.index(b"\0", name_off)].decode("ascii", "replace")
            if name != module:
                continue
            out += [struct.unpack_from("<I", self.d, aoff + 8 * j)[0] for j in range(anum)]
        return out


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("crs", help="static.crs (from the game's RomFS)")
    ap.add_argument("cros", nargs="*", help="the game's .cro modules (for --imports)")
    ap.add_argument("--patched", help="write the words the loader patches (one address per line)")
    ap.add_argument("--imports", help="write the .text addresses the modules import (address and mode)")
    ap.add_argument("--module-name", default="|static|", help="the static module's import name")
    args = ap.parse_args(argv)
    with open(args.crs, "rb") as f:
        crs = Cro(f.read())
    text_start, text_size, _ = crs.segments[0]
    if args.patched:
        patched = sorted(set(crs.import_patches()))
        with open(args.patched, "w") as f:
            f.writelines(f"0x{a:08x}\n" for a in patched)
        print(f"{len(patched)} patched words ({sum(text_start <= a < text_start + text_size for a in patched)} in .text)")
    if args.imports:
        found: set[int] = set()
        for path in args.cros:
            with open(path, "rb") as f:
                cro = Cro(f.read())
            for so in cro.anonymous_imports(args.module_name):
                a = crs.address(so)
                if a is not None and so & 0xF == 0 and text_start <= a & ~1 < text_start + text_size:
                    found.add(a)
        with open(args.imports, "w") as f:
            f.writelines(f"0x{a & ~1:08x} {'thumb' if a & 1 else 'arm'}\n" for a in sorted(found))
        print(f"{len(found)} imported .text addresses from {len(args.cros)} modules")
    return 0


if __name__ == "__main__":
    sys.exit(main())
