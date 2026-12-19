#!/usr/bin/env python3
"""h1's USB audio as a computer records it: ten channels, the master on 1 and 2, eight mono stems on 3..10
(core/h1.h h1_stems). Standard library only.

    tools/h1_stems.py REC.wav                  each stem's level, half a second at a time, and how far the eight
                                               stems are from the master's middle (what is left is the effects
                                               over the mix)
    tools/h1_stems.py REC.wav --split DIR      the master as a stereo WAV and the eight stems as mono WAVs in DIR
    tools/h1_stems.py REC.wav --split DIR --pairs
                                               a recording from h1 0.4.0, whose channels 3..10 are four stereo
                                               stems: the master and the four stems as five stereo WAVs
    tools/h1_stems.py REC.wav --check          tests/run_tests.sh: every stem heard, each on its own, and the
                                               stems adding up to the master's middle but for its effects

Most DAWs split a ten-channel input into tracks themselves; --split is for an app that records the file whole."""
import math
import os
import struct
import sys
import wave

NSTEM = 8
NAMES = ["master"] + [f"stem{p}" for p in range(1, NSTEM + 1)]
PAIR_NAMES = ["master", "stem1", "stem2", "stem3", "stem4"]


def read(path):
    w = wave.open(path)
    if w.getnchannels() != 10 or w.getsampwidth() != 2:
        sys.exit(f"{path}: {w.getnchannels()} channels of {8 * w.getsampwidth()} bits, not h1's ten of 16")
    n = w.getnframes()
    s = struct.unpack(f"<{n * 10}h", w.readframes(n))
    return w.getframerate(), [s[c::10] for c in range(10)]


def rms(x):
    return math.sqrt(sum(v * v for v in x) / len(x)) if x else 0.0


def write(path, rate, chans):
    n = len(chans[0])
    w = wave.open(path, "wb")
    w.setnchannels(len(chans))
    w.setsampwidth(2)
    w.setframerate(rate)
    fr = [0] * (len(chans) * n)
    for c, x in enumerate(chans):
        fr[c::len(chans)] = x
    w.writeframes(struct.pack(f"<{len(fr)}h", *fr))
    w.close()


def split(path, rate, ch, out, pairs):
    os.makedirs(out, exist_ok=True)
    base = os.path.splitext(os.path.basename(path))[0]
    if pairs:
        names = PAIR_NAMES
        for p, name in enumerate(names):
            write(os.path.join(out, f"{base}-{name}.wav"), rate, [ch[2 * p], ch[2 * p + 1]])
    else:
        names = NAMES
        write(os.path.join(out, f"{base}-master.wav"), rate, [ch[0], ch[1]])
        for p in range(1, NSTEM + 1):
            write(os.path.join(out, f"{base}-stem{p}.wav"), rate, [ch[p + 1]])
    print(f"{len(ch[0])} frames: {', '.join(base + '-' + x + '.wav' for x in names)} in {out}")


def levels(ch, a, b):
    """the master's middle (left and right halved, as a stem is) and each stem's level, frames a..b"""
    mid = [(x + y) / 2 for x, y in zip(ch[0][a:b], ch[1][a:b])]
    return [rms(mid)] + [rms(ch[p + 1][a:b]) for p in range(1, NSTEM + 1)]


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    rate, ch = read(sys.argv[1])
    n = len(ch[0])
    if "--split" in sys.argv:
        split(sys.argv[1], rate, ch, sys.argv[sys.argv.index("--split") + 1], "--pairs" in sys.argv)
        return
    step = rate // 2 if "--check" not in sys.argv else rate // 4
    rows = [levels(ch, a, a + step) for a in range(0, n, step)]
    mid = [(ch[0][i] + ch[1][i]) / 2 for i in range(n)]
    resid = rms([mid[i] - sum(ch[c][i] for c in range(2, 10)) for i in range(n)])
    master = rms(mid)
    if "--check" not in sys.argv:
        print("   s  " + " ".join(f"{x:>7}" for x in NAMES))
        for i, r in enumerate(rows):
            print(f"{i * step / rate:4.1f}  " + " ".join(f"{v:7.0f}" for v in r))
        print(f"master {master:.0f}, master less the stems {resid:.0f} ({resid / max(master, 1e-9):.0%})")
        return
    # tests/stems.txt: seven layers on stems 1..7, each note at its own place in the loop, and an eighth instrument
    # played by hand on stem 8: each stem heard, and somewhere nearly all the master is on it alone
    bad = []
    for p in range(1, NSTEM + 1):
        if max(r[p] for r in rows) < 20:
            bad.append(f"stem {p} silent")
        elif max(r[p] / r[0] for r in rows if r[0] > 20) < 0.6:
            bad.append(f"stem {p} never most of the master")
    for i, r in enumerate(rows):                     # none sounds while the master is silent
        if r[0] < 2 and max(r[1:]) > 2:
            bad.append(f"{i * step / rate:.2f} s: a stem without the master")
    if resid > 0.2 * master:
        bad.append(f"the stems are {resid / master:.0%} off the master")
    mute = os.path.join(os.path.dirname(sys.argv[1]), "stems_mute.wav")
    if os.path.exists(mute):                         # layer 1 muted: stem 1 silent, the hand still on stem 8
        _, mc = read(mute)
        whole = levels(mc, 0, len(mc[0]))
        r = levels(mc, 0, rate // 2)
        if whole[1] > 2 or r[NSTEM] < 0.6 * r[0]:
            bad.append(f"layer 1 muted: stem 1 at {whole[1]:.0f}, stem {NSTEM} at {r[NSTEM]:.0f}, "
                       f"the master at {r[0]:.0f}")
    if bad:
        sys.exit("stems: " + "; ".join(bad))
    print(f"stems: eight heard, each on its own, {resid / master:.0%} of the master is not on them (its effects)")


if __name__ == "__main__":
    main()
