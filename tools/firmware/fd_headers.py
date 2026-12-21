import os, sys, struct, collections
sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
fd = open(os.path.join(OUT, "fdata_r4.bin"), "rb").read()

cands = []
for off in range(0, 0x580000, 4):
    d0, d1, d2, d3, d4 = struct.unpack_from("<5I", fd, off)
    if d3 == 0 and d4 == 0 and 0x100 <= d0 < 0x20000 and 0x40 <= d1 < 0x100000 and 0x40 <= d2 < 0x200000:
        cands.append((off, d0, d1, d2))
print("candidates:", len(cands))
c0 = collections.Counter(d0 for _, d0, _, _ in cands)
print("d0 histogram top:", [(hex(k), v) for k, v in c0.most_common(20)])
# show by d0 values count>2
for (off, d0, d1, d2) in cands[:200]:
    print("  %06x: d0=%06x d1=%6x d2=%7x nextguess=%x" % (off, d0, d1, d2, (off + 20 + d1 + 3) & ~3))
