import os, re, math, collections
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
for fn in ["code1.bin", "code2.bin", "fdata_r4.bin"]:
    data = open(os.path.join(OUT, fn), "rb").read()
    print("=" * 70)
    print(fn, len(data))
    # entropy per 16k
    bs = 16384
    row = []
    for off in range(0, len(data), bs):
        chunk = data[off:off + bs]
        cc = collections.Counter(chunk)
        ent = -sum((v / len(chunk)) * math.log2(v / len(chunk)) for v in cc.values())
        row.append((off, ent, cc[0] * 100.0 / len(chunk), cc[255] * 100.0 / len(chunk)))
    print("blocks:", len(row), "min ent %.2f max ent %.2f" % (min(r[1] for r in row), max(r[1] for r in row)))
    for off, ent, z, ff in row[:12]:
        print("  %06x ent=%.2f zero=%.1f ff=%.1f" % (off, ent, z, ff))
    # low entropy blocks
    low = [r for r in row if r[1] < 5.0]
    print("  low-entropy blocks:", [(hex(r[0]), round(r[1], 2), round(r[2], 1)) for r in low[:20]])
    # utf-8 cyrillic strings
    found = []
    for m in re.finditer(rb"(?:[\xd0\xd1][\x80-\xbf]|[\x20-\x7e]){5,}", data):
        try:
            s = m.group().decode("utf-8")
        except Exception:
            continue
        cyr = sum(1 for ch in s if "\u0400" <= ch <= "\u04ff")
        if cyr >= 3:
            found.append((m.start(), s))
    print("  utf8 cyr strings:", len(found))
    for off, s in found[:40]:
        print("    %06x %r" % (off, s[:100]))
    # utf16be cyr
    found = []
    for m in re.finditer(rb"(?:\x04[\x10-\x4f]|[\x00\x20-\x7e])+", data):
        if len(m.group()) < 8 or len(m.group()) % 2: continue
        try:
            s = m.group().decode("utf-16be")
        except Exception:
            continue
        cyr = sum(1 for ch in s if "\u0400" <= ch <= "\u04ff")
        if cyr >= 3:
            found.append((m.start(), s))
    print("  utf16be cyr strings:", len(found))
    for off, s in found[:20]:
        print("    %06x %r" % (off, s[:100]))
