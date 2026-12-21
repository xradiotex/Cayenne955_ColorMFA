import os, struct, math, collections, re
D = r"C:\Users\user\AppData\Local\Temp\opencode\sharan"
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
os.makedirs(OUT, exist_ok=True)
code = open(os.path.join(D, "_sharan_code_.fcode"), "rb").read()
fd = open(os.path.join(D, "_sharan_flash_.fdata"), "rb").read()

def ror8(x, r):
    r &= 7
    return ((x >> r) | (x << (8 - r))) & 0xFF if r else x

def decode(buf, comp, r):
    return bytes((ror8((~b) & 0xFF, r) if comp else b) for b in buf) if False else bytes(ror8((~b) & 0xFF, r) if comp else b for b in buf)

size1 = struct.unpack_from("<I", code, 6)[0]
pos = 14 + size1 + 1
size2 = struct.unpack_from("<I", code, pos + 3)[0]
blk1 = code[14:14 + size1 + 1]
blk2 = code[pos + 11:pos + 11 + size2 + 1]
for nm, blk in [("code1", blk1), ("code2", blk2)]:
    for comp in (False, True):
        for r in range(8):
            dec = bytes(ror8((~b) & 0xFF, r) if comp else ror8(b, r) for b in blk)
            # score: printable ascii ratio + zero ratio
            c = collections.Counter(dec)
            ent = -sum((v / len(dec)) * math.log2(v / len(dec)) for v in c.values())
            printable = sum(1 for b in dec if 32 <= b < 127) * 100.0 / len(dec)
            zero = c[0] * 100.0 / len(dec)
            ff = c[255] * 100.0 / len(dec)
            if comp and r in (1, 3, 5, 7) or (not comp and r in (0,)):
                print("%s comp=%s r=%d ent=%.2f zero=%.1f%% ff=%.1f%% print=%.1f%%" % (nm, comp, r, ent, zero, ff, printable))
    dec = bytes(ror8((~b) & 0xFF, 3) for b in blk)
    open(os.path.join(OUT, nm + ".bin"), "wb").write(dec)
    print(nm, "decoded first 64 bytes:", dec[:64].hex(" "))
    # strings
    strs = [m.group().decode("latin1") for m in re.finditer(rb"[\x20-\x7e]{6,}", dec)]
    print(nm, "ascii strings:", len(strs), strs[:15])

# fdata
fsize = struct.unpack_from("<I", fd, 6)[0]
fblk = fd[14:14 + fsize]
for r in (3, 4):
    dec = bytes(ror8((~b) & 0xFF, r) for b in fblk)
    c = collections.Counter(dec)
    ent = -sum((v / len(dec)) * math.log2(v / len(dec)) for v in c.values())
    print("fdata ROR%d ent=%.3f zero=%.1f%% ff=%.1f%% first64=%s" % (r, ent, c[0] * 100.0 / len(dec), c[255] * 100.0 / len(dec), dec[:64].hex(" ")))
    open(os.path.join(OUT, "fdata_r%d.bin" % r), "wb").write(dec)
    strs = [m.group().decode("latin1") for m in re.finditer(rb"[\x20-\x7e]{6,}", dec[:100000])]
    print("  strings in first 100k:", len(strs), strs[:10])
