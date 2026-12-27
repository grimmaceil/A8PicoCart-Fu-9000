#!/usr/bin/env python3
"""a5200/a52_tab.c: a scan line's free cycles for each way ANTIC can fetch, and POKEY's two random sequences (a52.h).
Rules: Altirra Hardware Reference Manual, ANTIC's DMA timing (4.14) and POKEY's noise (5.5); checked against atari800's tables by the study.
usage: mka52tab.py OUT.c [OUT.bin: the same bytes, maps, 17-bit, 9-bit, for a comparison]"""
import sys

def line(width, md, off, idx, font, bits):
    """the 128 free cycles' beam cycles, then the free cycle at beam cycle 4, 6, 12, 106, 107, 114. Missiles 0, the list 1, 6, 7 and the players 2-5
    are the CPU's here: a52.c counts them itself, by what the line really fetches"""
    n, step, first = (32 + 8 * (width - 1)) >> md, 2 << md, 13 + 8 * (3 - width) + off
    taken, pending = set(), 0
    for i in range(115):
        t = any(on and first + d <= i <= 108 and (i - first - d) % step == 0 and (i - first - d) // step < n for on, d in ((idx, 0), (bits, 2), (font, 3)))
        pending |= 28 <= i <= 60 and i % 4 == 0      # nine refresh cycles, each at the first cycle from its own on that the picture leaves
        if t or pending:
            taken.add(i)
            pending &= t
    free = [i for i in range(300) if i not in taken]
    return free[:128] + [sum(i < c for i in free) for c in (4, 6, 12, 106, 107, 114)]

maps = [line(1, 0, 0, 0, 0, 0)]
for md, idx, font, bits in ((0, 1, 1, 0), (0, 0, 1, 0), (1, 1, 1, 0), (1, 0, 1, 0), (0, 0, 0, 1), (1, 0, 0, 1), (2, 0, 0, 1)):  # modes 2-5 first, following line; 6-7; 8-9; A-C; D-F
    maps += [line(1, md, 0, idx, font, bits)] + [line(w, md, o, idx, font, bits) for w in (2, 3) for o in range(8)]
r, p9 = 0x1FF, []
for _ in range(511):
    r = ((r >> 5 ^ r) & 1) << 8 | r >> 1
    p9.append(r & 255)
r, p17 = 0x1FFFF, []
for _ in range(16385):
    r = ((r >> 5 ^ r) & 255) << 9 | r >> 8
    p17.append(r >> 1 & 255)

def rows(b): return "\n".join(",".join(map(str, b[i:i + 48])) + "," for i in range(0, len(b), 48))
with open(sys.argv[1], "w", newline="\n") as f:
    f.write("/* made by tools/mka52tab.py: a52.h */\n#include \"a52.h\"\nconst lmap_t lmaps[120] = {\n")
    for m in maps: f.write("{{" + ",".join(map(str, m[:128])) + "}," + ",".join(map(str, m[128:])) + "},\n")
    f.write("};\nconst u8 poly17[16385] = {\n" + rows(p17) + "\n};\nconst u8 poly9[511] = {\n" + rows(p9) + "\n};\n")
if len(sys.argv) > 2:
    open(sys.argv[2], "wb").write(bytes(x for m in maps for x in m) + bytes(p17) + bytes(p9))
