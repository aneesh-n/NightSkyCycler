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

"""Build NightSkyCycler.esp: ESL-flagged, SSE form version 44, one MCM quest.

Run:  tools/pyenv/Scripts/python.exe projects/NightSkyCycler/mcm/build_esl.py [out.esp]
Default output: <this folder>/NightSkyCycler.esp

Layout copied from a working MCM plugin on this machine (Simple Offence Suppression MCM.esp):
  TES4 (flags 0x200 = ESL, master Skyrim.esm)
  GRUP QUST
    QUST NightSkyCyclerMCM: EDID, VMAD (script NightSkyCyclerMCM + alias script ski_playerloadgamealias),
         DNAM (start game enabled, run once OFF), NEXT, ANAM, ALST/ALID "PlayerAlias"/FNAM/ALFR 0x14/VTCK/ALED
The alias is MCM Helper's required "PlayerAlias" (Specific Reference = PlayerRef) running SKI_PlayerLoadGameAlias.
"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PLUGIN = 'NightSkyCycler.esp'
QUEST_SCRIPT = 'NightSkyCyclerMCM'
QUEST_EDID = 'NightSkyCyclerMCM'
MOD_DISPLAY = 'Night Sky Cycler'
QUEST_ID = 0x01000800      # master index 1 (this file; Skyrim.esm is index 0), ESL object id 0x800
PLAYER_REF = 0x00000014
FORM_VERSION = 44


def sub(tag, data=b''):
    assert len(data) < 0x10000
    return tag.encode('ascii') + struct.pack('<H', len(data)) + data


def zstr(s):
    return s.encode('cp1252') + b'\0'


def wstr(s):
    b = s.encode('cp1252')
    return struct.pack('<H', len(b)) + b


def record(tag, flags, formid, body, version=FORM_VERSION):
    return tag.encode('ascii') + struct.pack('<IIIIHH', len(body), flags, formid, 0, version, 0) + body


def group(label, body):
    return b'GRUP' + struct.pack('<I', 24 + len(body)) + label.encode('ascii') + struct.pack('<IHHHH', 0, 0, 0, 0, 0) + body


def vmad():
    v = struct.pack('<hhH', 5, 2, 1)                        # version, objFormat, scriptCount
    v += wstr(QUEST_SCRIPT) + b'\0' + struct.pack('<H', 1)  # script, status, propCount
    v += wstr('ModName') + bytes([2, 1]) + wstr(MOD_DISPLAY)  # string property
    v += bytes([2])                                          # quest fragments: unknown byte
    v += struct.pack('<H', 0) + wstr('')                     # fragmentCount, fileName
    v += struct.pack('<H', 1)                                # aliasCount
    v += struct.pack('<HhI', 0, 0, QUEST_ID)                 # alias object: unused, aliasID 0, quest
    v += struct.pack('<hhH', 5, 2, 1)                        # alias script version, objFormat, scriptCount
    v += wstr('ski_playerloadgamealias') + b'\0' + struct.pack('<H', 0)
    return v


def build():
    tes4_body = (sub('HEDR', struct.pack('<fII', 1.7, 1, 0x801))
                 + sub('CNAM', zstr('Night Sky Cycler'))
                 + sub('SNAM', zstr('MCM menu (MCM Helper) for the Night Sky Cycler SKSE plugin.'))
                 + sub('MAST', zstr('Skyrim.esm')) + sub('DATA', b'\0' * 8))
    tes4 = record('TES4', 0x200, 0, tes4_body)           # 0x200 = ESL
    qust_body = (sub('EDID', zstr(QUEST_EDID))
                 + sub('VMAD', vmad())
                 # flags 0x0111 = Start Game Enabled (0x1) + 0x10 + 0x100 as in the reference MCM; Run Once (0x4) off
                 + sub('DNAM', struct.pack('<HBBII', 0x0111, 0, 0xFF, 0, 0))
                 + sub('NEXT') + sub('ANAM', struct.pack('<I', 1))
                 + sub('ALST', struct.pack('<I', 0)) + sub('ALID', zstr('PlayerAlias'))
                 + sub('FNAM', struct.pack('<I', 0)) + sub('ALFR', struct.pack('<I', PLAYER_REF))
                 + sub('VTCK', struct.pack('<I', 0)) + sub('ALED'))
    return tes4 + group('QUST', record('QUST', 0, QUEST_ID, qust_body))


def verify(data):
    """Parse back: every record/group/subrecord size must tile exactly; check the facts we promised."""
    assert data[:4] == b'TES4'
    n_tes4 = struct.unpack_from('<I', data, 4)[0]
    flags, fid, _, ver = struct.unpack_from('<IIIH', data, 8)
    assert flags & 0x200, 'ESL flag missing'
    assert ver == FORM_VERSION and fid == 0
    pos = 24 + n_tes4
    assert data[pos:pos + 4] == b'GRUP' and data[pos + 8:pos + 12] == b'QUST'
    gsize = struct.unpack_from('<I', data, pos + 4)[0]
    assert pos + gsize == len(data), 'group size mismatch'
    rpos = pos + 24
    assert data[rpos:rpos + 4] == b'QUST'
    rsize, rflags, rfid = struct.unpack_from('<III', data, rpos + 4)
    assert rpos + 24 + rsize == len(data) and not rflags & 0x40000 and rfid == QUEST_ID
    assert 0x800 <= (rfid & 0xFFFFFF) <= 0xFFF, 'outside ESL range'
    body = data[rpos + 24:]
    p, tags = 0, []
    while p < len(body):
        t = body[p:p + 4].decode(); s = struct.unpack_from('<H', body, p + 4)[0]
        tags.append(t)
        if t == 'VMAD':
            check_vmad(body[p + 6:p + 6 + s])
        if t == 'DNAM':
            f = struct.unpack_from('<H', body, p + 6)[0]
            assert f & 1 and not f & 4
        p += 6 + s
    assert p == len(body), 'subrecord overrun'
    assert tags == ['EDID', 'VMAD', 'DNAM', 'NEXT', 'ANAM', 'ALST', 'ALID', 'FNAM', 'ALFR', 'VTCK', 'ALED'], tags
    return tags


def check_vmad(v):
    ver, fmt, nscr = struct.unpack_from('<hhH', v, 0)
    assert (ver, fmt, nscr) == (5, 2, 1)
    p = 6
    n = struct.unpack_from('<H', v, p)[0]; p += 2
    assert v[p:p + n].decode() == QUEST_SCRIPT; p += n + 1
    nprop = struct.unpack_from('<H', v, p)[0]; p += 2
    for _ in range(nprop):
        n = struct.unpack_from('<H', v, p)[0]; p += 2 + n
        typ = v[p]; p += 2
        assert typ == 2
        n = struct.unpack_from('<H', v, p)[0]; p += 2 + n
    assert v[p] == 2; p += 1
    fc = struct.unpack_from('<H', v, p)[0]; p += 2
    assert fc == 0
    n = struct.unpack_from('<H', v, p)[0]; p += 2 + n
    na = struct.unpack_from('<H', v, p)[0]; p += 2
    assert na == 1
    _, aid, qid = struct.unpack_from('<HhI', v, p); p += 8
    assert qid == QUEST_ID
    p += 4
    ns = struct.unpack_from('<H', v, p)[0]; p += 2
    assert ns == 1
    n = struct.unpack_from('<H', v, p)[0]; p += 2
    assert v[p:p + n] == b'ski_playerloadgamealias'; p += n + 1
    assert struct.unpack_from('<H', v, p)[0] == 0; p += 2
    assert p == len(v), 'VMAD trailing bytes'


if __name__ == '__main__':
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE / PLUGIN
    data = build()
    verify(data)
    out.write_bytes(data)
    verify(out.read_bytes())
    print(f'wrote {out} ({len(data)} bytes), parse-back OK')
