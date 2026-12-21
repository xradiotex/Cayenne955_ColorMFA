import os, sys, struct, collections
sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
fd = open(os.path.join(OUT, "fdata_r4.bin"), "rb").read()
c1 = open(os.path.join(OUT, "code1.bin"), "rb").read()
c2 = open(os.path.join(OUT, "code2.bin"), "rb").read()

# find SPIFI pointer-like aligned words
for nm, buf in [("code1", c1), ("code2", c2)]:
    base = 0x1a000000 if nm == "code1" else 0x1b000000
    vals = collections.Counter()
    for off in range(0, len(buf) - 4, 4):
        w = struct.unpack_from("<I", buf, off)[0]
        if 0x14000000 <= w < 0x14580000:
            vals[w] += 1
    print("===", nm, "aligned 0x14xxxxxx words:", sum(vals.values()), "unique", len(vals))
    for w, n in sorted(vals.items())[:60]:
        print("   %08x x%d  (fdata off %x)" % (w, n, w - 0x14000000))
    # likely real pointers: address inside fdata whose first dword is 0x0e58/0x0c58 or other plausible
    print("   filter by fdata header magic:")
    for w, n in sorted(vals.items()):
        o = w - 0x14000000
        if o + 20 <= len(fd):
            d0, d1, d2 = struct.unpack_from("<III", fd, o)
            if d0 in (0x0e58, 0x0c58) or (d0 < 0x10000 and d2 < 0x200000 and d2 > 100):
                print("     %08x x%d off=%x -> %08x %08x %08x" % (w, n, o, d0, d1, d2))
