import os, re, struct, collections
from capstone import *
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
c1 = open(os.path.join(OUT, "code1.bin"), "rb").read()
c2 = open(os.path.join(OUT, "code2.bin"), "rb").read()
fd = open(os.path.join(OUT, "fdata_r4.bin"), "rb").read()

def hd(buf, off, n):
    for i in range(off, min(off + n, len(buf)), 16):
        chunk = buf[i:i+16]
        print("%08x  %-48s %s" % (i, " ".join("%02x" % b for b in chunk), "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)))

print("### code1 decoded first 128")
hd(c1, 0, 128)
print("### code2 decoded first 128")
hd(c2, 0, 128)
print("### fdata decoded first 512")
hd(fd, 0, 512)

# capstone on code2 (thumb) from 0x10
md = Cs(CS_ARCH_ARM, CS_MODE_THUMB)
print("### code2 thumb disasm @0x10")
for i, ins in enumerate(md.disasm(c2[0x10:0x10+0x120], 0x10)):
    print("%06x  %-8s %s" % (ins.address, ins.mnemonic, ins.op_str))
    if i > 45: break

# strings in code1 / code2 - cyrillic cp1251, utf8, utf16
for nm, buf in [("code1", c1), ("code2", c2)]:
    for enc, pat, label in [
        ("cp1251", rb"(?:[\xc0-\xff]|[\x20-\x7e]){6,}", "cp1251"),
        ("utf-16le", rb"(?:[\x20-\x7e\x00-\x04]\x04?){0}", "utf16le"),
    ]:
        pass
    found = []
    for m in re.finditer(rb"(?:[\xc0-\xff]|[\x20-\x7e]){6,}", buf):
        s = m.group().decode("cp1251", "replace")
        cyr = sum(1 for ch in s if "\u0400" <= ch <= "\u04ff")
        if cyr >= 4 and cyr >= len(s) * 0.3:
            found.append((m.start(), s))
    print("###", nm, "cp1251-like strings:", len(found))
    for off, s in found[:60]:
        print("  %06x %r" % (off, s[:100]))
    # utf16le cyrillic
    found16 = []
    for m in re.finditer(rb"(?:[\x20-\x7e]|[\x00-\x04]\x04){0}", buf):
        pass
    for m in re.finditer(rb"(?:[\x20-\x7e]\x00|[\x00-\x04]\x04){4,}", buf):
        s = m.group().decode("utf-16le", "replace")
        found16.append((m.start(), s))
    print("###", nm, "utf16le cyr strings:", len(found16))
    for off, s in found16[:40]:
        print("  %06x %r" % (off, s[:100]))
