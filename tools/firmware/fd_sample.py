import os, sys, struct
sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
OUT = r"C:\Users\user\AppData\Local\Temp\opencode\decoded"
fd = open(os.path.join(OUT, "fdata_r4.bin"), "rb").read()

def show_rec(off, label="", maxbytes=400):
    d0, d1, d2, d3, d4 = struct.unpack_from("<5I", fd, off)
    print("### rec @%x %s d0=%x d1=%x d2=%x" % (off, label, d0, d1, d2))
    pay = fd[off+20:off+20+d1]
    for i in range(0, min(len(pay), maxbytes), 16):
        ch = pay[i:i+16]
        print("  %04x  %-48s" % (i, " ".join("%02x" % b for b in ch)))
    return pay

show_rec(0x5f2a8, "empty 8 bytes -> 0x25800")
show_rec(0x6d36c, "small 0x294", 0x11c)
show_rec(0x2ee21c, "small", 0x130)
show_rec(0x2ee358, "small", 0x90)
show_rec(0x2f837c, "icon", 0x100)
show_rec(0x31f9f8, "icon2", 0x100)
