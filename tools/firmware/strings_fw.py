import os, re, collections, struct, zlib, math

D = r"C:\Users\user\AppData\Local\Temp\opencode\sharan"
for name in ["_sharan_code_.fcode", "_sharan_flash_.fdata"]:
    p = os.path.join(D, name)
    data = open(p, "rb").read()
    print("=" * 70)
    print(name, len(data), hex(len(data)))
    # ASCII strings >= 5
    strs = [(m.start(), m.group().decode("latin1")) for m in re.finditer(rb"[\x20-\x7e]{5,}", data)]
    print("ascii strings >=5:", len(strs))
    for off, s in strs[:60]:
        print("  %08x %r" % (off, s[:100]))
    # UTF-16LE strings
    u16 = [(m.start(), m.group().decode("utf-16le", "replace")) for m in re.finditer(rb"(?:[\x20-\x7e]\x00){4,}", data)]
    print("utf16le strings:", len(u16))
    for off, s in u16[:40]:
        print("  %08x %r" % (off, s[:100]))
    # UTF-16BE
    u16b = [(m.start(), m.group().decode("utf-16be", "replace")) for m in re.finditer(rb"(?:\x00[\x20-\x7e]){4,}", data)]
    print("utf16be strings:", len(u16b))
    # Cyrillic cp1251/koi8 strings
    cyr = [(m.start(), m.group().decode("cp1251", "replace")) for m in re.finditer(rb"[\xc0-\xff\xa8\xb8\x20-\x7e]{6,}", data)]
    cyr = [(o, s) for o, s in cyr if sum(1 for ch in s if "\u0400" <= ch <= "\u04ff") >= 4]
    print("cyrillic cp1251-like strings:", len(cyr))
    for off, s in cyr[:30]:
        print("  %08x %r" % (off, s[:100]))
    # 2-byte value histogram (most common)
    if len(data) < 2_000_000:
        cnt = collections.Counter(data[i:i+2] for i in range(0, len(data) - 1, 2))
        print("top 2-byte pairs:", [(k.hex(), v) for k, v in cnt.most_common(12)])
        cnt4 = collections.Counter(data[i:i+4] for i in range(0, len(data) - 3, 4))
        print("top 4-byte words:", [(k.hex(), v) for k, v in cnt4.most_common(12)])
    # zero/ff runs
    runs = []
    i = 0
    n = len(data)
    while i < n:
        b = data[i]
        j = i + 1
        while j < n and data[j] == b and j - i < 100000:
            j += 1
        if j - i >= 512 and b in (0, 0xff):
            runs.append((i, j - i, b))
            i = j
        else:
            i = j if j - i > 1 else i + 1
    print("long runs (>=512 of 00/ff):", len(runs))
    for off, ln, b in runs[:30]:
        print("  %08x len=%d byte=%02x" % (off, ln, b))
