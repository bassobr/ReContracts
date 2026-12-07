#!/usr/bin/env python3
"""Disassembles the Direct3D 8 shaders (vs.1.1 / ps.1.x token streams) the game creates, from the exe - the source
the hand-written GLSL of Renderer=Vulkan follows (src/modern/shaders/game_*.vert/frag).

  python3 tools/d3dshader.py [address ...]     (default: the game's 4 vertex and 6 pixel shaders)"""
import os
import struct
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
SHADERS = {0x7762a8: 'vs 7a1bbc (position, colour, 3 uv sets)', 0x778618: 'vs 7a1bc0 (weather points)',
           0x778df0: 'vs 7a1bc4 (weather)', 0x77a580: 'vs 14da (position, colour, 2 uv sets)',
           0x775938: 'ps z', 0x775c88: 'ps curve2', 0x775ac8: 'ps curve', 0x775e28: 'ps offset',
           0x776078: 'ps finish', 0x776178: 'ps finishRamp'}
OPS = {0: ('nop', 0), 1: ('mov', 2), 2: ('add', 3), 3: ('sub', 3), 4: ('mad', 4), 5: ('mul', 3), 6: ('rcp', 2),
       7: ('rsq', 2), 8: ('dp3', 3), 9: ('dp4', 3), 10: ('min', 3), 11: ('max', 3), 12: ('slt', 3), 13: ('sge', 3),
       14: ('exp', 2), 15: ('log', 2), 16: ('lit', 2), 17: ('dst', 3), 18: ('lrp', 4), 19: ('frc', 2),
       20: ('m4x4', 3), 21: ('m4x3', 3), 22: ('m3x4', 3), 23: ('m3x3', 3), 24: ('m3x2', 3), 64: ('texcoord', 1),
       65: ('texkill', 1), 66: ('tex', 1), 67: ('texbem', 2), 68: ('texbeml', 2), 69: ('texreg2ar', 2),
       70: ('texreg2gb', 2), 71: ('texm3x2pad', 2), 72: ('texm3x2tex', 2), 73: ('texm3x3pad', 2),
       74: ('texm3x3tex', 2), 76: ('texm3x3spec', 3), 77: ('texm3x3vspec', 2), 78: ('expp', 2), 79: ('logp', 2),
       80: ('cnd', 4), 81: ('def', 5), 82: ('texreg2rgb', 2), 83: ('texdp3tex', 2), 85: ('texdp3', 2),
       86: ('texm3x3', 2), 87: ('texdepth', 1), 88: ('cmp', 4), 89: ('bem', 3), 0xfffd: ('phase', 0)}
REGS = {0: 'r', 1: 'v', 2: 'c', 3: 'a|t', 4: 'o', 5: 'oD', 6: 'oT'}
SRCMOD = ['', '-', '_bias', '-_bias', '_bx2', '-_bx2', '1-', '_x2', '-_x2', '_dz', '_dw']


def exe():
    data = open(os.path.join(ROOT, 'Hitman-Contracts', 'HitmanContracts.exe'), 'rb').read()
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    n, opt = struct.unpack_from('<H', data, pe + 6)[0], struct.unpack_from('<H', data, pe + 20)[0]
    sections = [struct.unpack_from('<II4xI', data, pe + 24 + opt + 40 * i + 8) for i in range(n)]

    def dword(address):
        rva = address - 0x400000
        for size, va, raw in sections:
            if va <= rva < va + size:
                return struct.unpack_from('<I', data, raw + rva - va)[0]
        raise ValueError(hex(address))
    return dword


def reg(token, pixel, dst):
    kind, number = token >> 28 & 7, token & 0x7ff
    if kind == 3:
        name = 't%d' % number if pixel else 'a%d' % number
    elif kind == 4:
        name = ['oPos', 'oFog', 'oPts'][number]
    else:
        name = REGS[kind] + str(number)
    if dst:
        mask = token >> 16 & 15
        mods = ('_sat' if token >> 20 & 1 else '') + {0: '', 1: '_x2', 2: '_x4', 3: '_x8', 15: '_d2', 14: '_d4', 13: '_d8'}.get(token >> 24 & 15, '?')
        return name + mods + ('' if mask == 15 else '.' + ''.join('xyzw'[i] for i in range(4) if mask >> i & 1))
    swizzle = token >> 16 & 0xff
    comps = ''.join('xyzw'[swizzle >> 2 * i & 3] for i in range(4))
    if token & 0x2000:
        name = name.replace('c', 'c[a0.x + ', 1) + ']'
    mod = SRCMOD[token >> 24 & 15]
    text = name + ('' if comps == 'xyzw' else '.' + (comps[0] if len(set(comps)) == 1 else comps))
    return ('-' + text if mod.startswith('-') else '1-' + text if mod == '1-' else text) + mod.lstrip('-').replace('1-', '')


def disassemble(dword, address):
    version = dword(address)
    pixel = version >> 16 == 0xffff
    out = ['%s.%d.%d' % ('ps' if pixel else 'vs', version >> 8 & 0xff, version & 0xff)]
    at = address + 4
    while True:
        token = dword(at)
        at += 4
        op = token & 0xffff
        if op == 0xffff:
            break
        if op == 0xfffe:
            at += 4 * (token >> 16 & 0x7fff)
            continue
        name, count = OPS.get(op, ('op%d' % op, 0))
        if op in (64, 66) and pixel and (version & 0xff) >= 4:
            count = 2  # (ps.1.4: texcrd / texld r, t)
        params = [dword(at + 4 * i) for i in range(count)]
        at += 4 * count
        if op == 81:
            text = '%s c%d, %s' % (name, params[0] & 0x7ff, ', '.join('%g' % struct.unpack('<f', struct.pack('<I', p))[0] for p in params[1:]))
        else:
            text = name + ' ' + ', '.join(reg(p, pixel, i == 0) for i, p in enumerate(params))
        out.append(('+ ' if token & 0x40000000 else '') + text)
    return out


def glsl_vs(dword, address):
    """vs.1.1 as GLSL over vec4 r[12], int a0, vreg(n), c[], vec4 oPos / oD[2] / oT[4] / oFog."""
    def src(token):
        kind, n = token >> 28 & 7, token & 0x7ff
        base = {0: 'r[%d]' % n, 1: 'vreg(%d)' % n}.get(kind, 'c[a0 + %d]' % n if token & 0x2000 else 'c[%d]' % n)
        swizzle = token >> 16 & 0xff
        comps = ''.join('xyzw'[swizzle >> 2 * i & 3] for i in range(4))
        mod = token >> 24 & 15
        assert mod in (0, 1), 'source modifier %d' % mod
        return ('-' if mod == 1 else '') + base, comps

    def full(s):
        return s[0] + ('' if s[1] == 'xyzw' else '.' + s[1])

    def scalar(s):  # (rcp / rsq: the swizzle's first component, w without one)
        return s[0] + '.' + (s[1][0] if s[1] != 'xyzw' else 'w')

    def dst(token):
        kind, n = token >> 28 & 7, token & 0x7ff
        mask = ''.join('xyzw'[i] for i in range(4) if token >> 16 & 1 << i)
        name = {0: 'r[%d]' % n, 3: 'a0', 4: ('oPos', 'oFog', 'oPts')[n % 3], 5: 'oD[%d]' % n, 6: 'oT[%d]' % n}[kind]
        assert not token >> 20 & 15, 'result modifier'
        return name, mask

    lines = []
    at = address + 4
    while True:
        token = dword(at)
        at += 4
        op = token & 0xffff
        if op == 0xffff:
            return lines
        if op == 0xfffe:
            at += 4 * (token >> 16 & 0x7fff)
            continue
        name, count = OPS[op]
        params = [dword(at + 4 * i) for i in range(count)]
        at += 4 * count
        d, mask = dst(params[0])
        s = [src(p) for p in params[1:]]
        f = [full(x) for x in s]
        if d == 'a0':
            lines.append('a0 = int(floor(%s));' % scalar(s[0]))
            continue
        e = {'mov': lambda: f[0], 'add': lambda: '%s + %s' % (f[0], f[1]), 'mul': lambda: '%s * %s' % (f[0], f[1]),
             'mad': lambda: '%s * %s + %s' % tuple(f), 'min': lambda: 'min(%s, %s)' % tuple(f),
             'max': lambda: 'max(%s, %s)' % tuple(f), 'dp3': lambda: 'vec4(dot((%s).xyz, (%s).xyz))' % tuple(f),
             'dp4': lambda: 'vec4(dot(%s, %s))' % tuple(f), 'slt': lambda: 'vec4(lessThan(%s, %s))' % tuple(f),
             'sge': lambda: 'vec4(greaterThanEqual(%s, %s))' % tuple(f), 'rcp': lambda: 'vec4(1.0 / %s)' % scalar(s[0]),
             'rsq': lambda: 'vec4(inversesqrt(abs(%s)))' % scalar(s[0])}[name]()
        lines.append('%s.%s = (%s).%s;' % (d, mask, e, mask) if mask != 'xyzw' else '%s = %s;' % (d, e))


if __name__ == '__main__':
    dword = exe()
    if sys.argv[1:2] == ['--glsl']:
        print('\n'.join(glsl_vs(dword, int(sys.argv[2], 16))))
        sys.exit()
    for address in [int(a, 16) for a in sys.argv[1:]] or SHADERS:
        print('; %x %s' % (address, SHADERS.get(address, '')))
        print('\n'.join(disassemble(dword, address)))
        print()
