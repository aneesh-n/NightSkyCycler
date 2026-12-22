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

"""Dump the record/subrecord tree of a Skyrim SE plugin (read only). Usage: python dump_esp.py file.esp [TYPE]"""
import struct, sys

def parse(data):
    out = []
    def walk(pos, end, depth):
        while pos < end:
            t = data[pos:pos+4].decode('latin1')
            size = struct.unpack_from('<I', data, pos+4)[0]
            if t == 'GRUP':
                out.append((depth, 'GRUP', data[pos+8:pos+12].decode('latin1'), size))
                walk(pos+24, pos+size, depth+1)
                pos += size
                continue
            flags, fid, vc, ver = struct.unpack_from('<IIIH', data, pos+8)
            body = data[pos+24:pos+24+size]
            out.append((depth, t, hex(fid), size, hex(flags), ver))
            if not flags & 0x40000:
                p = 0
                while p < len(body):
                    st = body[p:p+4].decode('latin1'); ss = struct.unpack_from('<H', body, p+4)[0]
                    if st == 'XXXX':
                        ss = struct.unpack_from('<I', body, p+6)[0]; p += 6
                        st = body[p:p+4].decode('latin1'); p += 2
                    out.append((depth+1, st, ss, body[p+6:p+6+ss]))
                    p += 6 + ss
                assert p == len(body), 'subrecord overrun'
            pos += 24 + size
        assert pos == end, 'group overrun'
    walk(0, len(data), 0)
    return out

if __name__ == '__main__':
    want = sys.argv[2] if len(sys.argv) > 2 else None
    show = want is None
    for e in parse(open(sys.argv[1], 'rb').read()):
        if e[0] == 0 or e[1] == 'GRUP' or e[1].isupper() and len(e) > 4 and e[0] == 1 and False:
            pass
        if len(e) > 4 or e[1] == 'GRUP':
            show = want is None or e[1] == want
        if show:
            print('  '*e[0], e[1:] if len(e) > 4 or e[1]=='GRUP' else (e[1], e[2], e[3][:96].hex() if e[1] in ('VMAD','DNAM','FNAM','ANAM','ALST','ALFR','VTCK','NEXT','ALED','HEDR') else e[3][:48]))
