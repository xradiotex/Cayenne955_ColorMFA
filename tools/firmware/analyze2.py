import os, collections, math, struct, hashlib

D = r"C:\Users\user\AppData\Local\Temp\opencode\sharan"
FCODE = os.path.join(D, "_sharan_code_.fcode")
FDATA = os.path.join(D, "_sharan_flash_.fdata")
code = open(FCODE, "rb").read()
data = open(FDATA, "rb").read()

def hd(buf, off, n=256, base=None):
    if base is None: base = off
    for i in range(off, min(off + n, len(buf)), 16):
        chunk = buf[i:i+16]
        hx = " ".join("%02x" % b for b in chunk)
        asc = "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)
        print("%08x  %-48s %s" % (i, hx, asc))

print("### FDATA header 0x00-0x60")
hd(data, 0, 0x60)
print("### FDATA around 0x580000")
hd(data, 0x57ff00, 0x300)
print("### FDATA around end 0x7fff00")
hd(data, 0x7fff00, 0x120)

# byte frequency
for nm, buf in [("fcode", code), ("fdata", data)]:
    c = collections.Counter(buf)
    print(nm, "distinct bytes:", len(c), "most common:", [(hex(k), v) for k, v in c.most_common(8)])
    c2 = collections.Counter(buf[1::2])
    print("  odd-index bytes most common:", [(hex(k), v) for k, v in c2.most_common(8)])
    c1 = collections.Counter(buf[0::2])
    print("  even-index bytes most common:", [(hex(k), v) for k, v in c1.most_common(8)])

# autocorrelation / xor period check on sample of fcode payload after header
for start, label, buf in [(0x20, "fcode@0x20", code), (0x20, "fdata@0x20", data)]:
    seg = buf[start:start + 400000]
    print("### period search", label)
    best = []
    for lag in list(range(1, 257)) + [512, 1024, 2048, 4096]:
        same = sum(1 for a, b in zip(seg[:20000], seg[lag:lag + 20000]) if a == b)
        best.append((same, lag))
    best.sort(reverse=True)
    print("  top equal-byte lags:", best[:12])
    # index of coincidence for bytes at lag
    # test 16-bit word repetition
    words = [seg[i:i+2] for i in range(0, 40000, 2)]
    cw = collections.Counter(words)
    print("  distinct 16-bit words in first 20k:", len(cw), "total:", len(words), "top:", [(k.hex(), v) for k, v in cw.most_common(5)])
