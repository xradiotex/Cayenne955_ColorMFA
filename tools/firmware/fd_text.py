import os, re, sys, struct
sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
fd = open(os.path.join(OUT, "fdata_r4.bin"), "rb").read()

# print region 0x560000-0x56c000 as strings with offsets, both cp1251 and ascii
start, end = 0x55c000, 0x56c000
i = start
print("=== printable runs / NUL-separated pieces ===")
# split by NUL and nontext
buf = fd[start:end]
# Show every byte as char map cp1251, replace nonprintable
out = []
for idx, b in enumerate(buf):
    if b == 0:
        out.append("|")
    elif 32 <= b < 127:
        out.append(chr(b))
    elif 0xC0 <= b <= 0xFF or b in (0xA8, 0xB8):
        out.append(bytes([b]).decode("cp1251"))
    else:
        out.append("{%02x}" % b)
s = "".join(out)
# wrap
for j in range(0, len(s), 120):
    off = start + j
    # bytes per char not equal due to {} but ok for rough
    print("%06x %s" % (off, s[j:j+120]))
