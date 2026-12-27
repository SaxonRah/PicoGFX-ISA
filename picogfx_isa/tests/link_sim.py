#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Runs the programs in common/link.pio on two simulated chips with their own
clocks (200 and 150 MHz) and a wire delay between them. It checks the bits and
the timing margin of the logic, not voltages, ringing or crosstalk."""
import random, re, sys, bisect
from pathlib import Path

root = Path(__file__).resolve().parent.parent
MOSI, SCK, MISO = 16, 17, 24                 # names of the wires here

def programs(path):
    out, cur, defs = {}, None, {}
    for line in path.read_text().splitlines():
        line = line.split(';')[0].strip().replace(',', ' ')
        if not line: continue
        w = line.split()
        if w[0] == '.define': defs[w[1]] = w[2]
        elif w[0] == '.program': cur = out[w[1]] = dict(code=[], wrap=(0, 0))
        elif w[0] == '.wrap_target': cur['wrap'] = (len(cur['code']), 0)
        elif w[0] == '.wrap': cur['wrap'] = (cur['wrap'][0], len(cur['code']) - 1)
        elif w[0].startswith('.'): pass
        else:
            m = re.fullmatch(r'(.*?)(?:\s+side\s+(\d))?(?:\s*\[(\d+)\])?', line)
            cur['code'].append((m[1].split(), None if m[2] is None else int(m[2]), int(m[3] or 0)))
    return out

class Wire:
    def __init__(self): self.t, self.v = [-1e9], [0]
    def set(self, t, v):
        if v != self.v[-1]: self.t.append(t); self.v.append(v)
    def at(self, t): return self.v[bisect.bisect_right(self.t, t) - 1]

class SM:
    def __init__(self, prog, mhz, div, phase, sck, din, dout, delay, words=()):
        self.p, self.step, self.sys = prog, 1000 / mhz * div, 1000 / mhz
        self.t, self.pc, self.wait = phase, 0, 0
        self.sck, self.din, self.dout, self.delay = sck, din, dout, delay
        self.out = [b for w in words for b in w]; self.inp = []
    def pin(self, w): return w.at(self.t - 2 * self.sys - self.delay)   # two synchronizer stages
    def tick(self):
        if self.wait: self.wait -= 1
        else:
            op, side, d = self.p['code'][self.pc]
            if side is not None: self.sck.set(self.t, side)
            stall = False
            if op[0] == 'wait': stall = self.pin(self.sck) != int(op[1])
            elif op[0] == 'in': self.inp.append(self.pin(self.din))
            elif op[0] == 'out':
                if self.out: self.dout.set(self.t, self.out.pop(0))
                else: stall = True
            elif op[0] != 'nop': raise SystemExit('unknown instruction %r' % (op,))
            if not stall:
                self.wait = d
                self.pc = self.p['wrap'][0] if self.pc == self.p['wrap'][1] else self.pc + 1
        self.t += self.step

def frame(P, div, wire_ns, rng):
    bits = lambda: [rng.getrandbits(1) for _ in range(256)]
    a, b = bits(), bits()
    mosi, sck, miso = Wire(), Wire(), Wire()
    tx = SM(P['link_slave_tx'], 150, 1, rng.random() * 6, sck, None, miso, wire_ns, [b])
    rx = SM(P['link_slave_rx'], 150, 1, tx.t, sck, mosi, None, wire_ns)
    ma = SM(P['link_master'], 200, div, 1000 + rng.random() * 5, sck, miso, mosi, wire_ns, [a])
    end = 1000 + (256 * 4 + 8) * ma.step + 200
    sms = [tx, rx, ma]
    while True:
        s = min(sms, key=lambda x: x.t)
        if s.t > end: break
        s.tick()
    return rx.inp == a and ma.inp[:256] == b and len(ma.inp) == 256 and sck.at(end) == 0

def main():
    P = programs(root / 'common/link.pio')
    port = (root / 'common/port.h').read_text()
    divs = [int(x) for x in re.search(r'GFX_LINK_DIV\s+\{([\d,]+)\}', port)[1].split(',')]
    khz = [int(x) for x in re.search(r'GFX_LINK_KHZ\s+\{([\d,]+)\}', port)[1].split(',')]
    assert [round(200000 / 4 / d) for d in divs] == khz, 'speed tables differ'
    rng, limit = random.Random(1), {}
    for d, k in zip(divs, khz):
        if k < 1000: continue                    # slow to simulate, nothing new
        limit[k] = max((w for w in range(0, 61, 5) if all(frame(P, d, w, rng) for _ in range(3))), default=None)
        print('%6d kHz: right with up to %s ns of delay each way' % (k, limit[k]))
    ok = all(limit[k] is not None and limit[k] >= 10 for k in (1000, 2000, 5000, 6250, 8333))
    print('PASS: PIO link, both directions' if ok else 'FAIL')
    return 0 if ok else 1
sys.exit(main())
