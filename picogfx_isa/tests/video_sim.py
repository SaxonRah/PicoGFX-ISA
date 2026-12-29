#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Runs both programs of daughter/video.pio together, cycle by cycle, for two rounds of the monitor, and compares each
of the 17 wires in each of the 800 x 525 cycles with 640x480 VGA. stdin: the 525 words of gfx_vga_sync (test.c)."""
import random, re, sys
from pathlib import Path

def programs(path):
    out, cur = {}, None
    for line in path.read_text().splitlines():
        line = line.split(';')[0].strip().replace(',', ' ')
        if not line: continue
        w = line.split()
        if w[0] == '.program': cur = out[w[1]] = dict(code=[], wrap=[0, 0], label={})
        elif w[0] == '.wrap_target': cur['wrap'][0] = len(cur['code'])
        elif w[0] == '.wrap': cur['wrap'][1] = len(cur['code']) - 1
        elif w[0].endswith(':'): cur['label'][w[0][:-1]] = len(cur['code'])
        else:
            m = re.fullmatch(r'(.*?)(?:\s*\[(\d+)\])?', line)
            cur['code'].append((m[1].split(), int(m[2] or 0)))
    return out

EXEC = {0xc004: ['irq', 'set', '4'], 0xa042: ['nop']}

class SM:
    def __init__(self, prog, words, base):
        self.p, self.words, self.base = prog, iter(words), base
        self.pc = self.wait = self.x = self.isr = self.osr = self.left = 0
        self.then, self.mask, self.level = None, 0, 0   # pins of this one
    def tick(self, irq):
        """irq: whether flag 4 was set before this cycle. Returns 1: sets it, -1: clears it."""
        fill = self.left == 0
        ret = self.go(irq)
        if fill and self.left == 0: self.osr, self.left = next(self.words), 32   # autopull, for the cycle after
        return ret
    def out(self, n):
        v = self.osr & ((1 << n) - 1); self.osr >>= n; self.left -= n
        assert self.left >= 0
        return v
    def pins(self, v, n): self.level = v << self.base
    def go(self, irq):
        if self.wait: self.wait -= 1; return 0
        if self.then: op, d, special, self.then = self.then, 0, True, None
        else: (op, d), special = self.p['code'][self.pc], False
        ret, jump = 0, None
        if op[0] == 'out':
            if self.left == 0: return 0                 # waits for the next word
            v = self.out(int(op[2]))
            if op[1] == 'pins': self.pins(v, int(op[2]))
            elif op[1] == 'exec': self.then = EXEC[v]
            else: assert op[1] == 'null'
        elif op[0] == 'set': assert op[1] == 'x' and int(op[2]) < 32; self.x = int(op[2])
        elif op[0] == 'in': n = int(op[2]); self.isr = (self.isr << n | self.x & ((1 << n) - 1)) & 0xffffffff
        elif op[:2] == ['mov', 'isr']: self.isr = 0
        elif op[:2] == ['mov', 'x']: self.x = self.isr
        elif op[:2] == ['mov', 'pins']: self.pins(0, 16)
        elif op[0] == 'wait':
            assert op[1:] == ['1', 'irq', '4']
            if not irq: return 0
            ret = -1
        elif op[0] == 'irq': ret = 1
        elif op[0] == 'jmp':
            assert op[1] == 'x--'
            if self.x: jump = self.p['label'][op[2]]
            self.x = (self.x - 1) & 0xffffffff
        elif op[0] != 'nop': raise SystemExit('unknown instruction %r' % (op,))
        self.wait = d
        if not special:
            self.pc = jump if jump is not None else self.p['wrap'][0] if self.pc == self.p['wrap'][1] else self.pc + 1
        return ret

def main():
    P = programs(Path(__file__).resolve().parent.parent / 'daughter/video.pio')
    assert sum(len(p['code']) for p in P.values()) <= 32
    sync = [int(x) for x in sys.stdin.read().split()]
    assert len(sync) == 525
    rng, rounds = random.Random(1), 2
    rows = [[rng.getrandbits(16) & 0xffdf for _ in range(320)] for _ in range(240 * rounds)]
    words = (r[i] | r[i + 1] << 16 for f in range(rounds + 1) for y in range(480) for r in [rows[(240 * f + y // 2) % len(rows)]] for i in range(0, 320, 2))
    colors = SM(P['gfx_video'], words, 0)
    wires = SM(P['gfx_sync'], iter(sync[-1:] + sync * (rounds + 1)), 16)   # a blank line first: the colors have to be ready to wait
    wires.level = 3 << 16
    irq, got = 0, []
    for _ in range(800 * 525 * rounds + 820):
        a, b = colors.tick(irq), wires.tick(irq)
        if a: irq = 0
        if b: irq = 1
        got.append(colors.level | wires.level)
    def want(n):
        f, n = divmod(n, 800 * 525); y, x = divmod(n, 800)
        c = rows[240 * f + y // 2][x // 2] if y < 480 and x < 640 else 0
        return c | (0 if 656 <= x < 752 else 1) << 16 | (0 if y in (490, 491) else 1) << 17
    first = next(i for i, v in enumerate(got) if v & 0xffff == rows[0][0])
    assert first < 820
    for n in range(800 * 525 * rounds):
        if got[first + n] != want(n): raise SystemExit('FAIL: round %d line %d cycle %d: %05x, not %05x' % (n // 420000, n % 420000 // 800, n % 800, got[first + n], want(n)))
    print('PASS: both video programs, %d cycles, all colors and syncs' % (800 * 525 * rounds))
main()
