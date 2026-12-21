import sys, re
sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
fd = open(OUT + r"\fdata_r4.bin", "rb").read()
lo, hi = 0x563000, 0x56b000
seg = fd[lo:hi]
# runs of cp1251 letters, digits, punctuation
def is_cyr(b):
    return 0xC0 <= b <= 0xFF or b == 0xA8 or b == 0xB8
res = []
i = 0
n = len(seg)
while i < n:
    b = seg[i]
    if (0x20 <= b < 0x7F) or is_cyr(b):
        j = i
        while j < n and ((0x20 <= seg[j] < 0x7F) or is_cyr(seg[j])):
            j += 1
        if j - i >= 4:
            raw = seg[i:j]
            try:
                s = raw.decode("cp1251")
            except Exception:
                s = repr(raw)
            res.append((lo + i, j - i, s))
        i = j
    else:
        i += 1
# filter: has cyrillic
cy = [r for r in res if any(is_cyr(b) for b in seg[r[0]-lo:r[0]-lo+r[1]])]
print("all runs", len(res), "cyr runs", len(cy))
for off, ln, s in cy[:400]:
    print("%06x %3d  %s" % (off, ln, s))
