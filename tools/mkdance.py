#!/usr/bin/env python3
"""mkdance.py CLIPS_DIR: the dance floor's moves, dance_data.h, out of motion capture (vis.c's picture; run again only for other clips or loops).

The clips: CMU Graphics Lab Motion Capture Database (mocap.cs.cmu.edu, NSF EIA-0196217), free for any use, as Bruce Hahne's BVH files
(github.com/una-dinosauria/cmu-mocap, data/NNN/NNN_NN.bvh). They aren't in the repository.
A dance is a loop of a clip whose ends meet, each of 13 points' three coordinates a sum of K sines: no seam, any tempo, any view, about 1 KB.
Points: the middle of the hips (over the floor), then from there: the left hip, the middle of the shoulders, the left shoulder, the head's top, elbows, hands,
knees, feet (left, right). The right hip and shoulder are the left ones' mirrors. Units: 1/120 of the dancer's height."""
import sys
import numpy as np

# the clip; its loop in seconds; sines; beats a loop; the view, 256 a turn, 0 from the front (found by the shoulders); where (dance.h's places); what the clip is
DANCES = [
    ("141_12", 1.1, 2.75, 8, 4, 0, "DISCO", "the twist"),
    ("93_03", 0.7, 2.7, 10, 4, 20, "BARN", "Charleston"),
    ("55_01", 12.1, 14.5, 8, 4, 0, "MEADOW", "whirl"),
    ("05_10", 0.4, 6.2, 12, 12, 0, "STAGE", "ballet"),
    ("90_31", 3.6, 6.8, 12, 8, 0, "SNOW", "Russian dance"),
    ("90_30", 6.8, 9.0, 8, 4, 0, "TENT", "Russian dance, for a polka"),
    ("143_34", 1.3, 4.9, 12, 8, 0, "FARM", "chicken dance"),
    ("90_32", 3.6, 5.6, 6, 4, 64, "MOON", "moonwalk"),
    ("143_35", 0.5, 4.9, 12, 8, 0, "BEACH", "Macarena"),
    ("60_08", 5.7, 10.55, 14, 8, 0, "DISCO", "salsa"),
    ("55_20", 28.3, 33.35, 12, 8, 0, "STAGE", "hippo ballerina"),
    ("55_02", 1.6, 5.0, 8, 8, 0, "BEACH", "lambada"),
]
NAMES = ["LeftUpLeg", "RightUpLeg", "LeftArm", "RightArm", "Head_end", "LeftForeArm", "RightForeArm", "LeftHand", "RightHand",
         "LeftLeg", "RightLeg", "LeftFoot", "RightFoot"]
UNIT = 120


def bvh(path):
    """NAMES' places, 120 a second: frames x joints x 3"""
    head, motion = open(path).read().split("MOTION")
    names, par, off, ch, stack = [], [], [], [], [-1]
    for w in (l.split() for l in head.splitlines()):
        if not w:
            continue
        if w[0] in ("ROOT", "JOINT", "End"):
            names.append(w[1] if w[0] != "End" else names[-1] + "_end"), par.append(stack[-1]), ch.append([]), off.append(None)
        elif w[0] == "{":
            stack.append(len(names) - 1)
        elif w[0] == "}":
            stack.pop()
        elif w[0] == "OFFSET":
            off[-1] = np.array(w[1:4], float)
        elif w[0] == "CHANNELS":
            ch[-1] = w[2:]
    m = np.array([l.split() for l in motion.splitlines() if len(l.split()) > 20], float)
    n, k, rot, pos = len(m), 0, [], []
    for j in range(len(names)):
        r, t = np.tile(np.eye(3), (n, 1, 1)), np.tile(off[j], (n, 1))
        for c in ch[j]:
            a, k = m[:, k], k + 1
            if c.endswith("position"):
                t[:, "XYZ".index(c[0])] = a
                continue
            x, y = [(1, 2), (2, 0), (0, 1)]["XYZ".index(c[0])]
            q = np.tile(np.eye(3), (n, 1, 1))
            q[:, x, x] = q[:, y, y] = np.cos(np.radians(a))
            q[:, y, x] = np.sin(np.radians(a))
            q[:, x, y] = -q[:, y, x]
            r = r @ q
        p = par[j]
        rot.append(r if p < 0 else rot[p] @ r)
        pos.append(t if p < 0 else pos[p] + np.einsum("nij,nj->ni", rot[p], t))
    return np.stack([pos[names.index(x)] for x in NAMES], 1)


def main():
    out, total, worst = [], 0, 0
    for i, (clip, t0, t1, k, beats, yaw, place, what) in enumerate(DANCES):
        q = bvh(f"{sys.argv[1]}/{clip}.bvh")
        floor = q[60:, 11:, 1].min()
        q = (q - [0, floor, 0]) / (q[60:, 4, 1] - floor).max() * UNIT        # (frame 0 is the T-pose)
        q = q[round(t0 * 120):round(t1 * 120)]
        hip, sh = (q[:, 0] + q[:, 1]) / 2, (q[:, 2] + q[:, 3]) / 2
        p = np.stack([hip] + [x - hip for x in (q[:, 0], sh, q[:, 2], *q[:, 4:].transpose(1, 0, 2))], 1)
        n = len(p)
        yaw = round(yaw + np.arctan2(*(p[:, 3] - p[:, 2])[:, [2, 0]].mean(0)) * 128 / np.pi) & 255
        p -= ((p[-1] - p[0]) * n / (n - 1))[None] * (np.arange(n) / n - .5)[:, None, None]      # the ends meet (and a walk stays in its place)
        p[:, 0, [0, 2]] -= p[:, 0, [0, 2]].mean(0)
        f = np.fft.rfft(p, axis=0) / n
        c = np.rint(np.concatenate([f[:1].real] + [np.stack([2 * f[h].real, -2 * f[h].imag]) for h in range(1, k + 1)])).astype(int)
        assert abs(c).max() < 128, (clip, abs(c).max())
        a = 2 * np.pi * np.arange(n)[:, None] * np.arange(1, k + 1) / n
        back = c[0] + np.einsum("th,hpc->tpc", np.cos(a), c[1::2]) + np.einsum("th,hpc->tpc", np.sin(a), c[2::2])
        err = np.sqrt(((back - p) ** 2).sum(2)) / UNIT
        worst = max(worst, err.mean())
        print(f"{clip} {what}: {n / 120:.2f} s, {c.size} bytes, off by {err.mean():.3f} of the height, {err.max():.2f} at most")
        out.append((f"dnc_{clip}", c.reshape(len(c), -1), k, beats, yaw, place, what))
        total += c.size
    with open(sys.argv[2] if len(sys.argv) > 2 else "source/Pico VSCode Project/a8_pico_cart/dance_data.h", "w", newline="\n") as w:
        w.write("// tools/mkdance.py's: the dances, 13 points' x, y, z as sums of sines: a row of 39 constants, then two a sine, its cosine's and its own.\n"
                "// Motion capture: mocap.cs.cmu.edu (the database was created with funding from NSF EIA-0196217)\n")
        for name, c, *_ in out:
            w.write(f"static const int8_t {name}[] = {{" + ",\n".join(",".join(map(str, r)) for r in c) + "};\n")
        w.write("static const struct { const int8_t *c; uint8_t k, beats, yaw, place; } dances[] = {\n")
        for name, c, k, beats, yaw, place, what in out:
            w.write(f"\t{{{name}, {k}, {beats}, {yaw}, {place}}},\t\t// {what}\n")
        w.write("};\n")
    print(f"{len(out)} dances, {total} bytes")


if __name__ == "__main__":
    main()
