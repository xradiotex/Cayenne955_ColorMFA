#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Cayenne955_ColorMFA 2.0.0 - извлечение оригинальных ресурсов ColorMFA
из _sharan_flash_.fdata и генерация C++-ассетов для прошивки.

Что делает скрипт:
  1. Декодирует .fdata (ror8(~b, 4)).
  2. Находит записи (20-байтовый заголовок, теги 0x47/0x58) и распаковывает
     нужные записи встроенным LZ-декодером ColorMFA.
  3. Извлекает:
       - фоны (записи 0,1,4,5,6,8,9,13,14,15,17,18) -> RGB565 + LZ4;
       - оригинальные альфа-шрифты (запись 24): 24x28 (секция 0x29d40) и
         20x28 UI/меню (секция 0x75bf0) -> 4-bit alpha;
       - иконки (26x26 / 50x31 / 54x54, записи 483..538, 357..400, 794..813);
       - циферблаты приборов (583,587,595,597, RGBA5551 + LZ4);
       - изображения авто сверху (1269/1280, RGBA5551);
       - строки интерфейса (1291, CP1251 -> UTF-8).
  4. Пишет C++-файлы в src/assets/.
  5. По --previews DIR сохраняет PNG-превью и текст строк.

Пример:
  python tools/firmware/extract_assets.py \
      --fdata path/to/_sharan_flash_.fdata \
      --out src/assets --previews out_preview
"""
import argparse
import os
import struct
import sys

# ---------------------------------------------------------------- .fdata codec
def ror8(v, r):
    return ((v >> r) | ((v & ((1 << r) - 1)) << (8 - r))) & 0xFF


def decode_fdata(path):
    raw = open(path, "rb").read()
    if raw[:6] != b"DFD_DD":
        raise ValueError("bad .fdata header")
    size = struct.unpack_from("<I", raw, 6)[0]
    body = raw[14:14 + size]
    return bytes(ror8((~b) & 0xFF, 4) for b in body)


def find_records(fd):
    pos = 0
    recs = []
    while pos + 20 <= len(fd):
        d0, d1, d2, d3, d4 = struct.unpack_from("<5I", fd, pos)
        if ((d0 & 0xFF) in (0x47, 0x58) and 0 <= (d0 >> 8) <= 0x40 and
                d3 == 0 and d4 == 0 and 0 < d1 <= len(fd) - pos - 20 and
                0 < d2 <= 0x10000000):
            recs.append((pos, d0, d1, d2))
            pos = (pos + 20 + d1 + 3) & ~3
        else:
            pos += 4
    return recs


def decompress_record(fd, off, d0, d1, d2):
    rec = fd[off:off + 20 + d1]
    tag = d0 & 0xFF
    if tag not in (0x47, 0x58):
        return None
    ip = (d0 >> 8) & 0xFF
    payload = rec[20:20 + d1]
    if not payload:
        return b""
    mask = (1 << ip) - 1
    out = bytearray()
    sl = payload[0]
    bit = 0x80
    inp = 1
    lr = d1
    while True:
        if len(out) >= d2:
            return bytes(out[:d2])
        if inp >= lr:
            return bytes(out)
        b0 = payload[inp]
        r4 = inp
        inp += 1
        if (bit & sl) != 0:
            b1 = payload[r4 + 1] if r4 + 1 < lr else 0
            if b0 >= 0x80:
                b2 = payload[r4 + 2] if r4 + 2 < lr else 0
                inp = r4 + 3
                val = b2 | ((((b0 & 0x7F) << 8) | b1) << 8)
                off_b = val & mask
                ln = val >> ip
            else:
                inp = r4 + 2
                off_b = ((b0 << 8) | b1) & 0xFFF
                ln = b0 >> 4
            total = 3 + ln
            if off_b == 0 or off_b > len(out):
                return bytes(out)
            for _ in range(total):
                out.append(out[len(out) - off_b])
        else:
            out.append(b0)
        bit >>= 1
        if bit == 0:
            if inp >= lr:
                return bytes(out)
            sl = payload[inp]
            inp += 1
            bit = 0x80


# ---------------------------------------------------------------- LZ4 block
def lz4_compress(data):
    """Простой жадный LZ4-блок (совместим со стандартным декодером)."""
    n = len(data)
    out = bytearray()
    table = {}
    i = 0

    def emit(lit, moff=0, mlen=0):
        litlen = len(lit)
        ml = mlen - 4 if mlen else 0
        tok = (min(litlen, 15) << 4) | (min(ml, 15) if mlen else 0)
        out.append(tok)
        if litlen >= 15:
            r = litlen - 15
            while r >= 255:
                out.append(255)
                r -= 255
            out.append(r)
        out.extend(lit)
        if mlen:
            out.extend(struct.pack("<H", moff))
            if ml >= 15:
                r = ml - 15
                while r >= 255:
                    out.append(255)
                    r -= 255
                out.append(r)

    lit = bytearray()
    while i < n:
        best = 0
        boff = 0
        if i + 4 <= n:
            key = bytes(data[i:i + 4])
            cands = table.get(key)
            if cands:
                for cand in cands:
                    off = i - cand
                    if off <= 0 or off > 65535:
                        continue
                    l = 4
                    while i + l < n and data[cand + l] == data[i + l] and l < 65535:
                        l += 1
                    if l > best:
                        best = l
                        boff = off
            if len(cands or ()) < 8:
                table.setdefault(key, []).append(i)
            else:
                cands[(i >> 3) % len(cands)] = i
        if best >= 6:
            emit(lit, boff, best)
            lit = bytearray()
            i += best
        else:
            lit.append(data[i])
            i += 1
            if len(lit) == 65535:
                emit(lit)
                lit = bytearray()
    if lit:
        emit(lit)
    return bytes(out)


def lz4_decompress(src, raw_size):
    out = bytearray()
    i = 0
    n = len(src)
    while i < n:
        tok = src[i]
        i += 1
        ll = tok >> 4
        if ll == 15:
            while True:
                b = src[i]
                i += 1
                ll += b
                if b != 255:
                    break
        out.extend(src[i:i + ll])
        i += ll
        if i >= n:
            break
        off = src[i] | (src[i + 1] << 8)
        i += 2
        ml = tok & 15
        if ml == 15:
            while True:
                b = src[i]
                i += 1
                ml += b
                if b != 255:
                    break
        ml += 4
        for _ in range(ml):
            out.append(out[-off])
    if len(out) != raw_size:
        raise ValueError("LZ4 roundtrip mismatch: %d != %d" % (len(out), raw_size))
    return bytes(out)


# ---------------------------------------------------------------- converters
def rgba5551_to_rgb565_bytes(d, transparent_skip=False):
    out = bytearray(len(d) // 2 * 2)
    j = 0
    for i in range(0, len(d), 2):
        v = d[i] | (d[i + 1] << 8)
        if transparent_skip and not (v & 0x8000):
            c = 0
        else:
            r = v & 31
            g = (v >> 5) & 31
            b = (v >> 10) & 31
            g6 = (g << 1) | (g >> 4)
            c = (r << 11) | (g6 << 5) | b
        out[j] = c & 0xFF
        out[j + 1] = (c >> 8) & 0xFF
        j += 2
    return bytes(out)


def mask5_to_rgb565_bytes(d):
    out = bytearray()
    for v in d:
        v &= 31
        g6 = (v << 1) | (v >> 4)
        c = (v << 11) | (g6 << 5) | v
        out += struct.pack("<H", c)
    return bytes(out)


# ---------------------------------------------------------------- font
FONT_MAP = {}
for i in range(16):
    FONT_MAP[i + 1] = ord("a") + i
FONT_MAP.update({
    17: 0x2713, 18: ord("_"), 19: 0x00B6,
    24: 0x2191, 25: 0x2193, 26: 0x2192, 27: 0x2190, 28: 0x20,
    29: 0x21C4, 30: 0x25B2, 31: 0x25BC,
    32: 0x20, 33: ord("!"), 34: ord('"'), 35: ord("#"),
    36: ord("$"), 37: ord("%"), 38: ord("&"), 39: ord("'"),
    40: ord("("), 41: ord(")"), 42: ord("*"), 43: ord("+"),
    44: ord(","), 45: ord("-"), 46: ord("."), 47: ord("/"),
    64: ord("@"), 91: ord("["), 92: ord("\\"), 93: ord("]"),
    94: ord("^"), 95: 0x00C4, 96: 0x00D6, 97: 0x00DC,
    98: 0x00B4, 99: ord("."), 100: ord(","), 101: 0x00A0,
    102: ord("_"), 104: 0x2013, 105: 0x25B6, 106: 0x25E4,
    107: 0x00B0, 108: 0x00A0, 109: ord("*"), 110: ord(">"),
    111: ord("/"), 112: 0x25B6,
    123: ord("{"), 124: ord("|"), 125: ord("}"), 126: 0x203E,
    127: 0x00A0,
})
for i in range(10):
    FONT_MAP[48 + i] = ord("0") + i
FONT_MAP.update({58: ord(":"), 59: ord(";"), 60: ord("<"), 61: ord("="),
                 62: ord(">"), 63: ord("?")})
for i in range(26):
    FONT_MAP[65 + i] = ord("A") + i
for i in range(10):
    FONT_MAP[113 + i] = ord("q") + i
# 192..255: CP1251 Cyrillic (А..Я, а..я)
for i in range(64):
    FONT_MAP[192 + i] = 0x0410 + i
# 128..191: Latin-1 accented/symbols (визуально по контактному листу)
LATIN_EXT = [
    0x00E1, 0x00E0, 0x00E9, 0x00E8, 0x00ED, 0x00EC, 0x00F3, 0x00F2,
    0x00FA, 0x00F9, 0x00F1, 0x00D1, 0x00E7, 0x00C7, 0x00DF, 0x00A5,
    0x00E2, 0x00E4, 0x00EA, 0x00EB, 0x00EE, 0x00EF, 0x00F4, 0x00F6,
    0x00FB, 0x00FC, 0x00F8, 0x00D8, 0x00C5, 0x00C3, 0x00EA, 0x00E9,
    0x00E6, 0x00C6, 0x00B0, 0x00E4, 0x00EA, 0x00EB, 0x00EE, 0x00EF,
    0x00F4, 0x00F6, 0x00FB, 0x00FC, 0x00F2, 0x00F1, 0x00F3, 0x00F4,
    0x00E4, 0x00E5, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB,
    0x00EC, 0x00ED, 0x00EE, 0x00EF, 0x00F0, 0x00F1, 0x00F2, 0x00F3,
]
for i, cp in enumerate(LATIN_EXT):
    FONT_MAP.setdefault(128 + i, cp)


def split_font_sec(d, sec, height=28):
    offs = struct.unpack_from("<256I", d, sec + 8)
    widths = d[sec + 0x500:sec + 0x600]
    base = sec + 0x600
    # Fallback for rec24-style sections without explicit width table.
    has_widths = any(widths)
    out = {}
    for k in range(1, 256):
        start = base + offs[k - 1]
        cw = 0
        if has_widths:
            cw = widths[k]
        if cw <= 0:
            if k < 255:
                diff = offs[k] - offs[k - 1]
                if diff <= 0 or diff % height:
                    continue
                cw = diff // height
            else:
                cw = 24 if height == 28 else 28
        if cw <= 0 or cw > 64:
            continue
        cell = d[start:start + cw * height]
        if len(cell) < cw * height:
            continue
        rows = [r for r in range(height) if any(cell[r * cw:(r + 1) * cw])]
        cols = [c for c in range(cw) if any(cell[r * cw + c] for r in range(height))]
        if not rows or not cols:
            out[k] = (0, 0, 0, 0, 0, cell, cw)
            continue
        x0, x1 = cols[0], cols[-1]
        y0, y1 = rows[0], rows[-1]
        out[k] = (x0, y0, x1 - x0 + 1, y1 - y0 + 1, cw, cell, cw)
    return out


def make_font_assets(d, rec24, sec=0x29D40, height=28):
    glyphs = split_font_sec(rec24, sec, height=height)
    rev = {}
    for k, cp in FONT_MAP.items():
        if cp is not None and cp not in rev:
            rev[cp] = k
    entries = []
    for cp, k in rev.items():
        if k not in glyphs:
            continue
        x0, y0, w, h, cw, cell, _ = glyphs[k]
        if w == 0 or h == 0:
            if cp in (0x20, 0x00A0):
                entries.append((cp, 0, 0, 0, 0, cw if cw > 0 else max(4, height // 4), b""))
            continue
        cov = bytearray(w * h)
        p = 0
        for y in range(y0, y0 + h):
            for x in range(x0, x0 + w):
                v = cell[y * cw + x]
                cov[p] = min(15, (v * 15 + 15) // 30)
                p += 1
        # 4-bit packing, low nibble first, byte-aligned per glyph
        packed = bytearray((len(cov) + 1) // 2)
        for i, v in enumerate(cov):
            if i & 1:
                packed[i >> 1] |= (v & 15) << 4
            else:
                packed[i >> 1] |= v & 15
        # Advance is the original glyph cell width from the section's width
        # table. Using ink width here made narrow glyphs (e.g. '1') overlap
        # the following glyph because xoff is a left bearing inside the cell.
        adv = cw if cw > 0 else max(x0 + w + 2, 4)
        if adv < x0 + w:
            adv = x0 + w
        entries.append((cp, w, h, x0, y0, adv, bytes(packed)))
    entries.sort(key=lambda e: e[0])
    return entries


# ---------------------------------------------------------------- extraction
def load_recs(fdata):
    fd = decode_fdata(fdata)
    recs = find_records(fd)
    cache = {}

    def get(idx):
        if idx not in cache:
            if idx < 0 or idx >= len(recs):
                raise IndexError(idx)
            off, d0, d1, d2 = recs[idx]
            cache[idx] = decompress_record(fd, off, d0, d1, d2)
        return cache[idx]

    return recs, get


def c_hex_array(name, data, per_line=24, qual="static const uint8_t"):
    lines = ["%s %s[%d] PROGMEM = {" % (qual, name, len(data))]
    for i in range(0, len(data), per_line):
        chunk = data[i:i + per_line]
        lines.append("  " + ",".join("0x%02X" % b for b in chunk) + ",")
    lines.append("};")
    return "\n".join(lines)


def write_asset_files(out_dir, get, previews=None):
    os.makedirs(out_dir, exist_ok=True)

    # ---------------- backgrounds
    bg_ids = [0, 1, 4, 5, 6, 8, 9, 13, 14, 15, 17, 18]
    bg_entries = []
    for rid in bg_ids:
        d = get(rid)
        if len(d) == 320 * 480 * 2:
            rgb = rgba5551_to_rgb565_bytes(d)
        elif len(d) == 320 * 480:
            rgb = mask5_to_rgb565_bytes(d)
        else:
            raise ValueError("unexpected bg %d len %d" % (rid, len(d)))
        comp = lz4_compress(rgb)
        lz4_decompress(comp, len(rgb))
        bg_entries.append((rid, comp, len(rgb)))

    lines = ['// Generated by tools/firmware/extract_assets.py - DO NOT EDIT', '#include "assets.h"']
    for j, (rid, comp, rawlen) in enumerate(bg_entries):
        lines.append(c_hex_array("kBgLz4_%d" % j, comp, 24))
    lines.append("const AssetBlob g_bgAssets[%d] = {" % len(bg_entries))
    for j, (rid, comp, rawlen) in enumerate(bg_entries):
        lines.append("  { kBgLz4_%d, %d, %d }, // rec %d" % (j, len(comp), rawlen, rid))
    lines.append("};")
    open(os.path.join(out_dir, "assets_bg.cpp"), "w", encoding="utf-8").write("\n".join(lines) + "\n")

    # ---------------- original alpha fonts (rec 24 / rec 25)
    # rec24 0x29d40: 24x28 normal; rec24 0x75bf0: 20x28 UI/menu font.
    # rec25 0x00000: 47px big font used by original main middle value/labels.
    rec24 = get(24)
    rec25 = get(25)
    font_entries = make_font_assets(None, rec24, 0x29D40, height=28)
    font_ui_entries = make_font_assets(None, rec24, 0x75BF0, height=28)
    font_big_entries = make_font_assets(None, rec25, 0x00000, height=47)
    total_bytes = sum(len(e[6]) for e in font_entries) + sum(len(e[6]) for e in font_big_entries)

    def font_block(symbol, entries, caption, line_height=28):
        bitmap = bytearray()
        glyph_lines = []
        for cp, w, h, x0, y0, adv, packed in entries:
            off = len(bitmap)
            bitmap.extend(packed)
            glyph_lines.append("  { %du, %u, %u, %d, %d, %u, %du }," %
                               (cp, w, h, x0, y0, adv, off))
        return [
            "// %s" % caption,
            "static const FontGlyph %s_glyphs[] = {" % symbol,
            *glyph_lines,
            "};",
            c_hex_array("%s_bitmap" % symbol, bitmap, 32),
            "extern const BitmapFont %s;" % symbol,
            "const BitmapFont %s = { %d, %s_glyphs, %d, %s_bitmap, 1 };" %
            (symbol, line_height, symbol, len(entries), symbol),
        ]

    flines = [
        '// Generated by tools/firmware/extract_assets.py - DO NOT EDIT',
        '// Original ColorMFA proportional-alpha fonts (rec 24/25).',
        '#include <Arduino.h>',
        '#include "../ui/font_data.h"',
        *font_block("font_orig", font_entries,
                    "24x28 normal font (rec24 sec 0x29d40).", line_height=28),
        *font_block("font_ui", font_ui_entries,
                    "20x28 UI/menu font (rec24 sec 0x75bf0).", line_height=28),
        *font_block("font_big", font_big_entries,
                    "47px big font (rec25 sec 0x00000).", line_height=47),
    ]
    open(os.path.join(out_dir, "font_orig.cpp"), "w", encoding="utf-8", newline="\n").write("\n".join(flines) + "\n")

    # ---------------- icons (5-bit masks)
    # Explicit dimensions for original records; generator supports arbitrary sizes.
    icon_dim_map = {
        300: (160,110), 301:(160,110), 313:(160,110), 314:(160,110), 321:(160,110),
        326:(160,110), 329:(160,110), 333:(160,110), 334:(160,110), 336:(160,110),
        339:(160,110), 340:(160,110), 344:(160,110), 345:(160,110), 348:(160,110),
        351:(160,110), 356:(160,110),
        357:(50,31), 358:(50,31), 361:(50,31), 363:(50,31), 364:(50,31), 367:(50,31),
        369:(50,31), 374:(50,31), 377:(50,31), 379:(50,31), 381:(50,31), 385:(50,31),
        388:(50,31), 396:(50,31), 397:(50,31), 398:(50,31), 400:(50,31),
        401:(60,60), 402:(60,60), 403:(60,60), 404:(60,60), 405:(60,60), 406:(60,60),
        407:(60,60), 408:(60,60), 409:(60,60), 410:(60,60), 411:(60,60), 412:(60,60), 413:(60,60),
        498:(52,26), 511:(52,26), 531:(52,26), 532:(52,26),
        539:(24,24), 540:(24,24), 541:(24,24), 542:(24,24),
        546:(60,60), 547:(60,60),
        558:(34,32), 559:(34,32), 560:(34,32), 561:(34,32), 562:(34,32), 563:(34,32), 564:(34,32), 565:(32,32),
        569:(26,26),
        643:(28,28), 644:(28,28), 645:(28,28), 646:(28,28), 647:(28,28),
        651:(26,26), 652:(26,26), 653:(26,26), 654:(26,26),
        794:(54,54), 795:(54,54), 796:(54,54), 797:(54,54), 798:(54,54), 799:(54,54),
        800:(54,54), 801:(54,54), 802:(54,54), 803:(54,54), 804:(54,54), 805:(54,54),
        806:(54,54), 807:(54,54), 808:(54,54), 809:(54,54), 810:(54,54), 811:(54,54), 812:(54,54), 813:(54,54),
    }
    icon_ids = []
    # small/top/status/menu icons
    icon_ids += [483, 484, 485, 487, 490, 495, 496, 497, 498, 502, 505, 506, 507, 523,
                 511, 512, 520, 522, 526, 529, 530, 531, 532, 533, 535, 536, 537, 538,
                 539, 540, 541, 542, 546, 547, 558, 559, 560, 561, 562, 563, 564, 565, 569]
    icon_ids += [357, 358, 361, 363, 364, 367, 369, 374, 377, 379, 381, 385, 388, 396, 397, 398, 400]
    icon_ids += [401,402,403,404,405,406,407,408,409,410,411,412,413]
    icon_ids += [643,644,645,646,647,651,652,653,654]
    icon_ids += [794,795,796,797,798,799,800,801,802,803,804,805,806,807,808,809,810,811,812,813]
    # keep order unique
    seen=set(); icon_ids=[x for x in icon_ids if not (x in seen or seen.add(x))]
    icon_dims = {}
    for rid in icon_ids:
        d = get(rid)
        n = len(d)
        if rid in icon_dim_map:
            w, h = icon_dim_map[rid]
        elif n == 676:
            w, h = 26, 26
        elif n == 1550:
            w, h = 50, 31
        elif n == 2916:
            w, h = 54, 54
        elif n == 3600:
            w, h = 60, 60
        elif n == 17600:
            w, h = 160, 110
        elif n == 1352:
            w, h = 52, 26
        elif n == 576:
            w, h = 24, 24
        elif n == 784:
            w, h = 28, 28
        else:
            # fallback square/known rect guesses
            w = int(n ** 0.5)
            h = n // w if w else 0
            if w*h != n:
                raise ValueError("icon %d unknown size %d" % (rid, n))
        if n != w * h:
            raise ValueError("icon %d size %d != %dx%d" % (rid, n, w, h))
        icon_dims[rid] = (w, h, d)
    ilines = ['// Generated by tools/firmware/extract_assets.py - DO NOT EDIT',
              '#include "assets.h"']
    for rid in icon_ids:
        w, h, d = icon_dims[rid]
        ilines.append(c_hex_array("kIcon_%d" % rid, d, 32))
    ilines.append("const MaskIcon g_maskIcons[] = {")
    for rid in icon_ids:
        w, h, d = icon_dims[rid]
        ilines.append("  { %d, %d, %d, kIcon_%d }," % (rid, w, h, rid))
    ilines.append("};")
    ilines.append("const uint16_t g_maskIconCount = %d;" % len(icon_ids))
    open(os.path.join(out_dir, "icon_assets.cpp"), "w", encoding="utf-8").write("\n".join(ilines) + "\n")

    # ---------------- gauge faces (RGBA5551, 286x286)
    face_ids = [575, 583, 585, 587, 591, 595, 597, 598]
    faces = []
    for rid in face_ids:
        d = get(rid)
        if len(d) == 286 * 286:
            # 5-bit grayscale mask -> RGBA5551 (alpha=1 where visible)
            exp = bytearray()
            for v in d:
                v &= 31
                w = 0 if v == 0 else (0x8000 | v | (v << 5) | (v << 10))
                exp += struct.pack("<H", w)
            d = bytes(exp)
        if len(d) != 286 * 286 * 2:
            raise ValueError("face %d len %d" % (rid, len(d)))
        comp = lz4_compress(d)
        lz4_decompress(comp, len(d))
        faces.append((rid, comp, len(d)))
    glines = ['// Generated by tools/firmware/extract_assets.py - DO NOT EDIT',
              '#include "assets.h"']
    for j, (rid, comp, rawlen) in enumerate(faces):
        glines.append(c_hex_array("kFaceLz4_%d" % j, comp, 24))
    glines.append("const uint16_t g_gaugeFaceIds[%d] = { %s };" %
                  (len(faces), ", ".join(str(f[0]) for f in faces)))
    glines.append("const AssetBlob g_gaugeFaceAssets[%d] = {" % len(faces))
    for j, (rid, comp, rawlen) in enumerate(faces):
        glines.append("  { kFaceLz4_%d, %d, %d }," % (j, len(comp), rawlen))
    glines.append("};")
    open(os.path.join(out_dir, "gauge_assets.cpp"), "w", encoding="utf-8").write("\n".join(glines) + "\n")

    # ---------------- car top sprites (124x81 RGBA5551, left half of 1269/1280)
    cars = []
    for rid in (1269, 1280):
        d = get(rid)
        half = d[:124 * 81 * 2]
        comp = lz4_compress(half)
        lz4_decompress(comp, len(half))
        cars.append((rid, comp, len(half)))
    clines = ['// Generated by tools/firmware/extract_assets.py - DO NOT EDIT',
              '#include "assets.h"']
    for j, (rid, comp, rawlen) in enumerate(cars):
        clines.append(c_hex_array("kCarLz4_%d" % j, comp, 24))
    clines.append("const AssetBlob g_carAssets[2] = {")
    for j, (rid, comp, rawlen) in enumerate(cars):
        clines.append("  { kCarLz4_%d, %d, %d }, // rec %d" % (j, len(comp), rawlen, rid))
    clines.append("};")
    open(os.path.join(out_dir, "car_assets.cpp"), "w", encoding="utf-8").write("\n".join(clines) + "\n")

    # ---------------- UI strings (rec 1291)
    sraw = get(1291)
    all_strings = [s.decode("cp1251", "replace") for s in sraw.split(b"\0")]
    all_strings = [s for s in all_strings if s]
    wanted = [
        "Приборы", "Настройки", "Фон", "Язык", "Цвета", "Меню", "Яркость",
        "Главный экран", "Сброс", "Система", "О системе", "Версия", "Профиль",
        "Темный", "Без узора", "Вид сверху", "Вид сбоку", "Без авто",
    ]
    chosen = []
    for q in wanted:
        chosen.append(q if q in all_strings else next((s for s in all_strings if q.lower() in s.lower()), q))
    slines = ['// Generated by tools/firmware/extract_assets.py - DO NOT EDIT',
              '#include "assets.h"',
              "const char *const g_origStrings[ORIG_STR_COUNT] = {"]
    for s in chosen:
        slines.append('  "%s",' % s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n"))
    slines.append("};")
    open(os.path.join(out_dir, "strings_orig.cpp"), "w", encoding="utf-8").write("\n".join(slines) + "\n")

    # ---------------- previews
    if previews:
        try:
            from PIL import Image, ImageDraw
        except Exception:
            Image = None
        os.makedirs(previews, exist_ok=True)
        if Image:
            # fonts sheet (first 255 mapped glyphs)
            sc = 2
            cols = 20
            cellw, cellh = 24 * sc + 4, 28 * sc + 14
            sheet = Image.new("L", (cols * cellw, ((len(font_entries) + cols - 1) // cols) * cellh), 24)
            dr = ImageDraw.Draw(sheet)
            for j, (cp, w, h, x0, y0, adv, packed) in enumerate(font_entries):
                if w == 0:
                    continue
                im = Image.new("L", (w, h), 0)
                px = []
                for i in range(w * h):
                    nb = packed[i >> 1]
                    v = (nb >> 4) if (i & 1) else (nb & 15)
                    px.append(v * 17)
                im.putdata(px)
                im = im.resize((w * sc, h * sc), Image.NEAREST)
                x = (j % cols) * cellw + 2
                y = (j // cols) * cellh + 12
                sheet.paste(im, (x, y))
                dr.text((x, y - 11), "%04X" % cp, fill=230)
            sheet.save(os.path.join(previews, "font_orig_sheet.png"))
            # backgrounds preview contact sheet
            bg_imgs = []
            for j, (rid, comp, rawlen) in enumerate(bg_entries):
                rgb = lz4_decompress(comp, rawlen)
                im = Image.frombuffer("RGB", (320, 480), b"", "raw", "BGR;16", 0, 1) if False else None
                # decode RGB565 manually
                im = Image.new("RGB", (320, 480))
                px = []
                for i in range(0, len(rgb), 2):
                    c = rgb[i] | (rgb[i + 1] << 8)
                    px.append((((c >> 11) & 31) * 255 // 31,
                               ((c >> 5) & 63) * 255 // 63,
                               (c & 31) * 255 // 31))
                im.putdata(px)
                bg_imgs.append((rid, im.resize((80, 120))))
            sheet = Image.new("RGB", (len(bg_imgs) * 84, 140), (30, 30, 30))
            dr = ImageDraw.Draw(sheet)
            for j, (rid, im) in enumerate(bg_imgs):
                sheet.paste(im, (j * 84 + 2, 18))
                dr.text((j * 84 + 2, 3), str(rid), fill=(255, 255, 255))
            sheet.save(os.path.join(previews, "backgrounds_sheet.png"))
            # icons sheet
            maxcell = 58
            cols = 10
            sheet = Image.new("L", (cols * maxcell, ((len(icon_ids) + cols - 1) // cols) * maxcell), 20)
            dr = ImageDraw.Draw(sheet)
            for j, rid in enumerate(icon_ids):
                w, h, d = icon_dims[rid]
                im = Image.new("L", (w, h), 0)
                im.putdata([min(255, v * 8) for v in d])
                x = (j % cols) * maxcell + (maxcell - w) // 2
                y = (j // cols) * maxcell + 2
                sheet.paste(im, (x, y))
            sheet.save(os.path.join(previews, "icons_sheet.png"))
            open(os.path.join(previews, "strings_1291.txt"), "w", encoding="utf-8").write("\n".join(all_strings))
    return len(font_entries), total_bytes, len(bg_entries), len(icon_ids), len(faces)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--fdata", required=True, help="path to _sharan_flash_.fdata")
    ap.add_argument("--out", default=os.path.join("src", "assets"),
                    help="output directory for generated C++ assets")
    ap.add_argument("--previews", default=None, help="optional directory for PNG previews")
    args = ap.parse_args()
    recs, get = load_recs(args.fdata)
    stats = write_asset_files(args.out, get, args.previews)
    print("records found: %d" % len(recs))
    print("generated: font_glyphs=%d font_bytes=%d backgrounds=%d icons=%d gauge_faces=%d" % stats)


if __name__ == "__main__":
    main()
