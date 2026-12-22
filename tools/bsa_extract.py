# Night Sky Cycler
# Copyright (C) 2026 NightSkyCycler authors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
# version, with the additional permissions in GPL-EXCEPTIONS.md (Modding Exception and GPL-3.0 Linking Exception).
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
# You should have received a copy of the GNU General Public License along with this program (LICENSE.txt). If not, see
# <https://www.gnu.org/licenses/>.

"""Extract single files from Skyrim SE/VR BSAs (v104/v105) by path, e.g. the vanilla textures\\sky\\skyrimgalaxy.dds.

usage: <pyenv python> <abs>/tools/bsa_extract.py <out dir> <inner path> [<inner path> ...]
Searches every "Skyrim - *.bsa" in the game Data folder (found through Steam); writes <out dir>/<file name>.
"""
import glob
import os
import struct
import sys
import zlib


def lz4_block(src, out):
    i, n = 0, len(src)
    while i < n:
        tok = src[i]; i += 1
        lit = tok >> 4
        if lit == 15:
            while True:
                b = src[i]; i += 1; lit += b
                if b != 255:
                    break
        out += src[i:i + lit]; i += lit
        if i >= n:
            break
        off = src[i] | src[i + 1] << 8; i += 2
        ml = tok & 15
        if ml == 15:
            while True:
                b = src[i]; i += 1; ml += b
                if b != 255:
                    break
        ml += 4
        st = len(out) - off
        if off >= ml:
            out += out[st:st + ml]
        else:
            for k in range(ml):
                out.append(out[st + k])


def lz4_frame(d):
    """minimal LZ4 frame decoder (no lz4 package in the project env)"""
    assert struct.unpack_from("<I", d)[0] == 0x184D2204, "not an LZ4 frame"
    flg = d[4]
    i = 6 + (8 if flg & 8 else 0) + (4 if flg & 1 else 0) + 1   # FLG BD [content size] [dict id] HC
    out = bytearray()
    while True:
        sz = struct.unpack_from("<I", d, i)[0]; i += 4
        if sz == 0:
            break
        raw = sz & 0x80000000
        sz &= 0x7FFFFFFF
        blk = d[i:i + sz]; i += sz
        if raw:
            out += blk
        else:
            lz4_block(blk, out)
        if flg & 0x10:
            i += 4   # block checksum
    return bytes(out)


def find(bsa, want):
    want = {w.lower().replace("/", "\\") for w in want}
    out = {}
    with open(bsa, "rb") as f:
        magic, ver, off, aflags, nfold, nfile, lfold, lfile, fflags = struct.unpack("<4sIIIIIIII", f.read(36))
        if magic != b"BSA\0" or ver not in (104, 105):
            return out
        rec = 24 if ver == 105 else 16
        folders = []
        for _ in range(nfold):
            r = f.read(rec)
            cnt = struct.unpack_from("<I", r, 8)[0]
            folders.append(cnt)
        entries = []
        for cnt in folders:
            ln = f.read(1)[0]
            name = f.read(ln)[:-1].decode("cp1252").lower()
            for _ in range(cnt):
                _, size, foff = struct.unpack("<QII", f.read(16))
                entries.append((name, size, foff))
        names = f.read(lfile).split(b"\0")
        for (folder, size, foff), fn in zip(entries, names):
            p = folder + "\\" + fn.decode("cp1252").lower()
            if p not in want:
                continue
            comp = bool(aflags & 4) != bool(size & 0x40000000)
            size &= 0x3FFFFFFF
            f.seek(foff)
            data = f.read(size)
            if aflags & 0x100:   # embedded file name
                data = data[1 + data[0]:]
            if comp:
                raw = struct.unpack_from("<I", data)[0]
                if ver == 105:
                    data = lz4_frame(data[4:])
                else:
                    data = zlib.decompress(data[4:])
                assert len(data) == raw, (p, len(data), raw)
            out[p] = data
    return out


def main():
    import importer_config   # finds the game through Steam (or importer.ini)
    extract(importer_config.load([])["skyrim_data"], sys.argv[1], sys.argv[2:])


def extract(data, outdir, want):
    """session 17: Data folder as a parameter (Sky Importer on other PCs)"""
    os.makedirs(outdir, exist_ok=True)
    left = {w.lower().replace("/", "\\") for w in want}
    for bsa in sorted(glob.glob(os.path.join(data, "Skyrim - *.bsa"))):
        got = find(bsa, left)
        for p, data in got.items():
            dst = os.path.join(outdir, p.rsplit("\\", 1)[-1])
            with open(dst, "wb") as fh:
                fh.write(data)
            print(f"{p} ({len(data)} bytes) from {os.path.basename(bsa)} -> {dst}")
            left.discard(p)
        if not left:
            break
    if left:
        raise SystemExit(f"not found: {sorted(left)}")


if __name__ == "__main__":
    main()
