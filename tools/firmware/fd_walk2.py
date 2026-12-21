import os, sys, struct, collections
sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
fd = open(os.path.join(OUT, "fdata_r4.bin"), "rb").read()

pos = 0
recs = []
while pos + 20 <= len(fd):
    d0, d1, d2, d3, d4 = struct.unpack_from("<5I", fd, pos)
    ok = (d3 == 0 and d4 == 0 and 0 < d1 < 0x400000 and 0 < d2 < 0x1000000 and d0 < 0x20000)
    if not ok:
        print("stop at %x: %08x %08x %08x %08x %08x bytes=%s" % (pos, d0, d1, d2, d3, d4, fd[pos:pos+24].hex()))
        break
    recs.append((pos, d0, d1, d2))
    pos = (pos + 20 + d1 + 3) & ~3
print("total recs:", len(recs), "end pos", hex(pos))
tot_pay = sum(d1 for _, _, d1, _ in recs)
print("sum payload sizes", hex(tot_pay), "file end data", hex(len(fd)))
# print all recs compactly
for i, (off, d0, d1, d2) in enumerate(recs):
    print("%3d %06x d0=%05x d1=%6x d2=%7x ratio=%.2f" % (i, off, d0, d1, d2, d2 / d1))

