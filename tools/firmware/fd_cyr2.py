import sys, re
sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
fd = open(OUT + r"\fdata_r4.bin", "rb").read()
lo, hi = 0x563f00, 0x56b000
seg = fd[lo:hi]
def is_cyr(b):
    return 0xC0 <= b <= 0xFF or b == 0xA8 or b == 0xB8
def is_word(b):
    return (0x30 <= b <= 0x39) or (0x41 <= b <= 0x5A) or (0x61 <= b <= 0x7A) or is_cyr(b) or b in (ord(' '), ord('-'), ord('.'), ord(','), ord(':'), ord('!'), ord('?'), ord('/'), ord('%'), ord('+'), ord('('), ord(')'), ord('>'), ord('<'), ord('='))
res = []
i = 0
n = len(seg)
while i < n:
    if is_word(seg[i]):
        j = i
        while j < n and is_word(seg[j]):
            j += 1
        raw = seg[i:j]
        # count cyrillic letters
        ncy = sum(1 for b in raw if is_cyr(b))
        # require mostly letters and at least 3 cyr, no rare cp1251 punctuation? (0xA8/0xB8 are letters)
        if ncy >= 3 and len(raw) >= 4:
            # heuristic: ratio of cyr+ascii letters
            nlet = sum(1 for b in raw if is_cyr(b) or (0x41 <= b <= 0x5A) or (0x61 <= b <= 0x7A))
            if nlet / len(raw) > 0.6:
                res.append((lo + i, len(raw), raw.decode("cp1251", errors="replace")))
        i = j
    else:
        i += 1
print("candidates:", len(res))
for off, ln, s in res:
    print("%06x %3d  %s" % (off, ln, s))
