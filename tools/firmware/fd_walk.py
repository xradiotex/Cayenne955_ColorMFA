import os, sys, struct, re
sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
fd = open(os.path.join(OUT, "fdata_r4.bin"), "rb").read()

def hd(off, n):
    for i in range(off, off+n, 16):
        ch = fd[i:i+16]
        txt = "".join(chr(b) if 32 <= b < 127 else ("\u2588" if 0xC0 <= b <= 0xFF else ".") for b in ch)
        print("%08x  %-48s %s" % (i, " ".join("%02x" % b for b in ch), txt))

for off in [0x2f260, 0x2f27c, 0x2f290, 0x2f8200, 0x2f8300, 0x2f837c, 0x2f8390, 0x2f9000, 0x2f9240, 0x314680, 0x3146b4, 0x31f9f8, 0x31fa10]:
    print("### @%x" % off)
    hd(off, 128)

# scan sequentially from 0 trying to follow records with 0x0e58 magic; print where chain breaks
pos = 0
count = 0
while pos < 0x580000:
    if fd[pos:pos+4] != struct.pack("<I", 0x0e58):
        print("chain break at %x (next 32 bytes):" % pos)
        hd(pos, 32)
        break
    size, usize = struct.unpack_from("<II", fd, pos+4)
    nxt = (pos + 20 + size + 3) & ~3
    count += 1
    if count <= 5 or pos > 0x2f0000:
        print("rec %d @%x size=%x usize=%x -> next %x (align check %d)" % (count, pos, size, usize, nxt, nxt - (pos + 20 + size)))
    if nxt <= pos:
        break
    pos = nxt
print("ended at", hex(pos), "count", count, "file bytes there:", fd[pos:pos+24].hex())
