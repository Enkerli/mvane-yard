#!/usr/bin/env python3
"""ir_speed.py IN.ll OUT.ll [UNIT]: fm1-base's ir_pass (fm1.toml), run over each unit's LLVM IR before its code is made.

Why: fm1.toml's o2_cflags hold -Os for every o2 unit, because Clipper (clipper/clp.c) is built at -Os, as Clipper
builds it. fm1-base has one set of flags for all o2 units, so synth.c (YARD's voices and WindCore, the audio path)
was built at -Os too: the inliner held to its size threshold, no loop unrolling. Clang 4 (JieLi's) decides those per
function, from the function's own `optsize` attribute; fm1-base makes the code from this pass's output at -O2. So
taking `optsize` off synth.c's functions gives synth.c -O2's code and leaves Clipper's exactly as it was (checked
2026-12-03: clp.o's code and data byte for byte the same with and without this pass; no synth.c function among the
64-bit-multiply notes).

  UNIT synth.c      every function defined there loses optsize (and minsize)
  anything else     copied unchanged (unity.c: the platform, which the unity build keeps small; clipper/clp.c)
"""
import re
import sys

SPEED_UNITS = {"synth.c"}


def strip_size(ir: str) -> str:
    groups = {}                                            # attribute group number -> its text
    for m in re.finditer(r"^attributes #(\d+) = \{(.*)\}$", ir, re.M):
        groups[int(m.group(1))] = m.group(2)
    nxt = max(groups, default=-1) + 1
    fast = {}                                              # old group -> the same without optsize/minsize

    def fast_group(n: int) -> int:
        nonlocal nxt
        if n not in fast:
            words = groups[n].split()
            if "optsize" not in words and "minsize" not in words:
                fast[n] = n
            else:
                fast[n] = nxt
                groups[nxt] = " ".join(w for w in words if w not in ("optsize", "minsize"))
                nxt += 1
        return fast[n]

    def on_define(m):                                      # `define ... #N ... {`: the definition's own group
        line = m.group(0)
        return re.sub(r" #(\d+)(?=[ {])", lambda g: f" #{fast_group(int(g.group(1)))}", line, count=1)

    out = re.sub(r"^define [^\n]*\{$", on_define, ir, flags=re.M)
    new = [f"attributes #{n} = {{{groups[n]}}}" for n in sorted(groups) if n not in
           {int(x) for x in re.findall(r"^attributes #(\d+) =", ir, re.M)}]
    return out.rstrip("\n") + "\n\n" + "\n".join(new) + "\n" if new else out


def main():
    src, dst = sys.argv[1], sys.argv[2]
    unit = sys.argv[3] if len(sys.argv) > 3 else None
    ir = open(src).read()
    if unit in SPEED_UNITS:
        ir2 = strip_size(ir)
        n = len(re.findall(r"^define ", ir2, re.M))
        print(f"  ir_speed {unit}: {n} functions without optsize (their code at -O2)")
        ir = ir2
    open(dst, "w").write(ir)


if __name__ == "__main__":
    main()
