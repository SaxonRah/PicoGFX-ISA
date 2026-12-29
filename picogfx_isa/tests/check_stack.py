#!/usr/bin/env python3
"""The deepest stack of both cores of the daughter, from the finished firmware.
   check_stack.py picogfx_vga.elf [arm-none-eabi-objdump]
Calls through pointers are not followed: the functions that draw pixels use no stack.
Interrupts come on top, so SPARE bytes have to stay free."""
import re, subprocess, sys

SPARE = {"main": 1024, "link_worker": 256}  # USB and video interrupts are on core 0
elf, objdump = sys.argv[1], (sys.argv[2:] or ["arm-none-eabi-objdump"])[0]
nm = subprocess.run([objdump, "-t", elf], check=True, capture_output=True, text=True).stdout
symbol = {l.split()[-1]: int(l.split()[0], 16) for l in nm.splitlines() if re.match(r"[0-9a-f]{8} ", l)}
frame, calls, name = {}, {}, ""


def registers(text):
    n = 0
    for part in re.sub(r"[{} ]", "", text).split(","):
        a, _, b = part.partition("-")
        n += int(b[1:]) - int(a[1:]) + 1 if b and a[1:].isdigit() else 1
    return n


for line in subprocess.run([objdump, "-d", "--no-show-raw-insn", elf], check=True, capture_output=True, text=True).stdout.splitlines():
    m = re.match(r"[0-9a-f]+ <(.+)>:", line)
    if m:
        name = m[1]
        frame[name], calls[name] = 0, set()
        continue
    m = re.match(r"\s*[0-9a-f]+:\t(\S+)\s*(.*)", line)
    if not m:
        continue
    op, args = m[1], m[2]
    if op.startswith(("push", "stmdb")) and (op.startswith("push") or args.startswith("sp!")):
        frame[name] += 4 * registers(args[args.index("{"):args.index("}") + 1])
    elif op.startswith("vpush"):
        frame[name] += (8 if "{d" in args else 4) * registers(args)
    elif op.startswith("str") and re.search(r"\[sp, #-(\d+)\]!", args):
        frame[name] += int(re.search(r"\[sp, #-(\d+)\]!", args)[1])
    elif op.startswith("sub") and re.match(r"sp, (sp, )?#(\d+)", args):
        frame[name] += int(re.match(r"sp, (sp, )?#(\d+)", args)[2])
    elif op.startswith("b"):
        t = re.search(r"<([^+>]+)>", args)
        if t and t[1] != name:
            calls[name].add(re.sub(r"^__(.+)_veneer$", r"\1", t[1]))


def deepest(f, path=()):
    if f in path or f not in frame:
        return 0, []
    under, way = max((deepest(c, path + (f,)) for c in calls[f]), default=(0, []), key=lambda x: x[0])
    return frame[f] + under, [f"{f} {frame[f]}"] + way


# printf is left out: nothing is being drawn while main prints.
below = max((deepest(c) for c in calls["main"] if c in ("turns_work", "g3d_draw", "g3d_help")), key=lambda x: x[0])
need = {"main": (frame["main"] + below[0], [f"main {frame['main']}"] + below[1]), "link_worker": deepest("link_worker")}
size = {"main": symbol["__StackTop"] - symbol["__scratch_y_end__"], "link_worker": symbol["__StackOneTop"] - max(symbol["__StackOneBottom"], symbol["__scratch_x_end__"])}
bad = False
for core, f in enumerate(need):
    used, way = need[f]
    ok = used + SPARE[f] <= size[f]
    bad |= not ok
    print(f"core {core}: {used} of {size[f]} bytes of stack, {'ok' if ok else 'TOO LITTLE LEFT'}: {', '.join(way)}")
print("FAIL: stacks" if bad else "PASS: stacks")
sys.exit(bad)
