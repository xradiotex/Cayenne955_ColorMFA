import os, sys, struct
sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
fd = open(os.path.join(OUT, "fdata_r4.bin"), "rb").read()

def hd(off, n, w=16):
    for i in range(off, off + n, w):
        ch = fd[i:i+w]
        txt = "".join(chr(b) if 32 <= b < 127 else ("\u2588" if 0xC0 <= b <= 0xFF else ".") for b in ch)
        print("%08x  %-48s %s" % (i, " ".join("%02x" % b for b in ch), txt))

for off in [0x0, 0x0e00, 0x0e58, 0x0e58+0x40, 0x0eb0, 0x1000, 0xd580, 0xd5bb, 0x4b000, 0x4aff0]:
    print("### @%x" % off)
    hd(off, 160)

# look at header dwords interpretations
for label, off in [("start", 0), ("@0x4b000", 0x4b000), ("@0xd5bb", 0xd5bb)]:
    print(label, [hex(x) for x in struct.unpack_from("<8I", fd, off)])
