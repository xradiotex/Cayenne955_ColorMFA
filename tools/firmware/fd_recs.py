import os, re, sys, struct, collections
sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
fd = open(os.path.join(OUT, "fdata_r4.bin"), "rb").read()

pat = struct.pack("<I", 0x0e58)
offs = [m.start() for m in re.finditer(re.escape(pat), fd)]
print("occurrences of 58 0e 00 00:", len(offs))
for o in offs[:80]:
    if o + 20 <= len(fd):
        vals = struct.unpack_from("<8I", fd, o)
        print("  %06x: %08x %08x %08x %08x %08x %08x" % (o, *vals[:6]))
print("last:", [hex(o) for o in offs[-10:]])
# gaps between consecutive starts
seq = offs
for a, b in list(zip(seq, seq[1:]))[:40]:
    print("  %06x -> %06x gap=%d (0x%x)" % (a, b, b - a, b - a))
