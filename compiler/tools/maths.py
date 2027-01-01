"""Writes modules/interpreter/maths_numbers.inc: the constants of maths.inc, each as a pair of numbers that add up to it.

python3 tools/maths.py          needs mpmath. Only to be run again when a table changes
"""

import os
import struct

from mpmath import atan, bernoulli, cos, euler, exp, floor, log, mp, mpf, pi, sin, sqrt, zeta

mp.prec = 1400


def near(x, bits):
    """the nearest number with that many bits"""
    if bits == 53:
        return float(x)
    return struct.unpack("f", struct.pack("f", float(x)))[0] if x == float(x) else nearest_single(x)


def nearest_single(x):
    """without rounding twice"""
    if not x:
        return 0.0
    e = int(floor(log(abs(x), 2))) - 23
    return float(mpf(int(mp.nint(x / mpf(2) ** e))) * mpf(2) ** e)


def pair(x, bits):
    high = near(x, bits)
    low = near(x - mpf(high), bits)
    return f"{{{word(high, bits)}, {word(low, bits)}}}"


def word(x, bits):
    return x.hex() + ("f" if bits == 24 else "")


def numbers(bits):
    P = lambda x: pair(x, bits)
    W = lambda x: word(near(x, bits), bits)
    out = []

    def one(name, x):
        out.append(f"static const N(Pair) N({name}) = {P(x)};")

    def many(name, xs, form=P, kind="N(Pair)"):
        xs = [form(x) for x in xs]
        rows = "\n".join("    " + ", ".join(xs[i : i + 3]) + "," for i in range(0, len(xs), 3))
        out.append(f"static const {kind} N({name})[{len(xs)}] = {{\n{rows}\n}};")

    one("ln2", log(2))
    one("halfpi", pi / 2)
    one("pi", pi)
    one("twooverrootpi", 2 / sqrt(pi))
    one("halflogtwopi", log(2 * pi) / 2)
    one("third", mpf(1) / 3)
    one("sixth", mpf(1) / 6)
    one("twelfth", mpf(1) / 12)
    one("euler", euler)
    one("halfzeta2", zeta(2) / 2)
    one("thirdzeta3", zeta(3) / 3)
    many("power", [mpf(2) ** (mpf(i) / 32) for i in range(32)])
    inverse = [near(mpf(64) / j, bits) for j in range(45, 92)]
    many("inverse", inverse, W, "F")
    many("loginverse", [-log(mpf(c)) for c in inverse])
    many("sines", [sin(mpf(i) / 16) for i in range(14)])
    many("cosines", [cos(mpf(i) / 16) for i in range(14)])
    many("arctangents", [atan(mpf(i) / 16) for i in range(17)])
    many("stirling", [bernoulli(2 * k) / (2 * k * (2 * k - 1)) for k in range(2, 13)], W, "F")
    many("zetas", [(-1) ** k * zeta(k) / k for k in range(4, 32)], W, "F")
    return out


whole = int(floor(2 / pi * mpf(2) ** (32 * 38)))
words = [f"0x{whole >> (32 * (37 - i)) & 0xFFFFFFFF:08X}" for i in range(38)]
text = ["/* Made by tools/maths.py. Each pair adds up to the number, with twice the digits of one. */", "#if MATHS_BITS == 53"]
text += ["/* 2 / pi, in binary, after the dot */", "static const uint32_t twooverpi[38] = {"]
text += ["    " + ", ".join(words[i : i + 8]) + "," for i in range(0, 38, 8)] + ["};"]
text += numbers(53) + ["#else"] + numbers(24) + ["#endif"]
here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
with open(f"{here}/modules/interpreter/maths_numbers.inc", "w", newline="\n") as f:
    f.write("\n".join(text) + "\n")
