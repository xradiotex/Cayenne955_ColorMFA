import sys, os, math, collections, re

D = r"C:\Users\user\AppData\Local\Temp\opencode\sharan"
for name in ["_sharan_code_.fcode", "_sharan_flash_.fdata"]:
    p = os.path.join(D, name)
    data = open(p, "rb").read()
    print("=" * 70)
    print(name, len(data), hex(len(data)))
    print("first 512 bytes:")
    for i in range(0, 512, 16):
        chunk = data[i:i + 16]
        hx = " ".join("%02x" % b for b in chunk)
        asc = "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)
        print("%08x  %-48s  %s" % (i, hx, asc))
    print("last 128 bytes:")
    tail = data[-128:]
    for i in range(0, 128, 16):
        chunk = tail[i:i + 16]
        hx = " ".join("%02x" % b for b in chunk)
        asc = "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)
        print("%08x  %-48s  %s" % (len(data) - 128 + i, hx, asc))
    # entropy per 64k
    print("entropy per 256KB block:")
    bs = 262144
    for off in range(0, len(data), bs):
        chunk = data[off:off + bs]
        c = collections.Counter(chunk)
        ent = -sum((v / len(chunk)) * math.log2(v / len(chunk)) for v in c.values())
        z = sum(1 for b in chunk if b == 0) * 100.0 / len(chunk)
        ff = sum(1 for b in chunk if b == 0xFF) * 100.0 / len(chunk)
        print("  %08x ent=%.3f zero=%.1f%% ff=%.1f%%" % (off, ent, z, ff))
