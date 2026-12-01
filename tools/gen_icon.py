#!/usr/bin/env python3
"""Offline generator for the embedded icon bytes in res/make-icon.ps1 (needs Pillow; NOT run by the build).

Builds a spec-conformant ICO (16/32/48 = 32-bit BMP DIB with doubled biHeight + zero AND mask, 256 = PNG,
exactly the layout resource compiler RC accepts) plus a 150x150 logo PNG, re-parses them to verify, and
rewrites the two base64 blocks in res/make-icon.ps1.   Usage: python3 tools/gen_icon.py
"""
import base64, io, re, struct, sys
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFilter

M = 1024  # master size


def lerp(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def vgrad(size, top, bot):
    w, h = size
    col = Image.new("RGBA", (1, h))
    for y in range(h): col.putpixel((0, y), lerp(top[:3], bot[:3], y / (h - 1)) + (255,))
    return col.resize((w, h))


def rr_mask(size, box, radius):
    m = Image.new("L", size, 0)
    ImageDraw.Draw(m).rounded_rectangle(box, radius, fill=255)
    return m


def master():
    img = Image.new("RGBA", (M, M), (0, 0, 0, 0))
    # tile: deep indigo-black squircle-ish tile with soft diagonal light
    tile_box = (40, 40, M - 40, M - 40)
    tile = vgrad((M, M), (44, 48, 66, 255), (10, 11, 18, 255))
    glow = Image.new("RGBA", (M, M), (0, 0, 0, 0))
    ImageDraw.Draw(glow).ellipse((-200, -420, M + 200, 420), fill=(120, 150, 255, 70))
    glow = glow.filter(ImageFilter.GaussianBlur(120))
    tile = Image.alpha_composite(tile, glow)
    fade = Image.linear_gradient("L").rotate(180).resize((M, 520)).point(lambda v: int(v * 0.16))  # soft top sheen
    sheen = Image.new("RGBA", (M, M), (255, 255, 255, 0)); sheen.paste(Image.new("L", (M, 520), 255), (0, 0), fade)
    sheen_a = Image.new("L", (M, M), 0); sheen_a.paste(fade, (0, 0)); sheen.putalpha(sheen_a)
    tile = Image.alpha_composite(tile, sheen)
    img.paste(tile, (0, 0), rr_mask((M, M), tile_box, 232))
    d = ImageDraw.Draw(img)
    # glass rim
    rim = Image.new("RGBA", (M, M), (0, 0, 0, 0))
    ImageDraw.Draw(rim).rounded_rectangle(tile_box, 232, outline=(255, 255, 255, 70), width=10)
    img = Image.alpha_composite(img, rim)
    # island pill (black, glassy rim) centred slightly above middle
    pill = (150, 350, M - 150, 674)
    sh = Image.new("RGBA", (M, M), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle((pill[0], pill[1] + 34, pill[2], pill[3] + 34), 162, fill=(0, 0, 0, 170))
    img = Image.alpha_composite(img, sh.filter(ImageFilter.GaussianBlur(26)))
    body = vgrad((M, M), (30, 31, 40, 255), (4, 4, 8, 255))
    img.paste(body, (0, 0), rr_mask((M, M), pill, 162))
    rim = Image.new("RGBA", (M, M), (0, 0, 0, 0))
    ImageDraw.Draw(rim).rounded_rectangle(pill, 162, outline=(255, 255, 255, 95), width=7)
    img = Image.alpha_composite(img, rim)
    # glowing accent dot (left): blue -> violet
    cx, cy, r = 330, 512, 78
    halo = Image.new("RGBA", (M, M), (0, 0, 0, 0))
    ImageDraw.Draw(halo).ellipse((cx - 150, cy - 150, cx + 150, cy + 150), fill=(10, 132, 255, 150))
    img = Image.alpha_composite(img, halo.filter(ImageFilter.GaussianBlur(46)))
    dot = Image.new("RGBA", (M, M), (0, 0, 0, 0))
    dd = ImageDraw.Draw(dot)
    for i in range(r, 0, -2):
        t = 1 - i / r
        dd.ellipse((cx - i, cy - i, cx + i, cy + i), fill=lerp((10, 132, 255), (191, 90, 242), t * 0.9) + (255,))
    ImageDraw.Draw(dot).ellipse((cx - 38, cy - 52, cx + 8, cy - 14), fill=(255, 255, 255, 120))
    img = Image.alpha_composite(img, dot)
    # equaliser bars (right)
    bars = Image.new("RGBA", (M, M), (0, 0, 0, 0))
    bd = ImageDraw.Draw(bars)
    for i, h in enumerate((70, 150, 104)):
        x = 600 + i * 78
        bd.rounded_rectangle((x, 512 - h // 2, x + 44, 512 + h // 2), 22, fill=(255, 255, 255, 235))
    img = Image.alpha_composite(img, bars)
    # soft top sheen on tile
    # clip everything to the tile shape
    a = ImageChops.multiply(img.getchannel("A"), rr_mask((M, M), tile_box, 232))
    img.putalpha(a)
    return img


def dib(img, n):
    im = img.resize((n, n), Image.LANCZOS).convert("RGBA")
    hdr = struct.pack("<IiiHHIIiiII", 40, n, n * 2, 1, 32, 0, n * n * 4 + ((n + 31) // 32) * 4 * n, 0, 0, 0, 0)
    px = bytearray()
    for y in range(n - 1, -1, -1):
        for x in range(n):
            r, g, b, a = im.getpixel((x, y))
            px += bytes((b, g, r, a))
    return hdr + bytes(px) + bytes(((n + 31) // 32) * 4 * n)


def build():
    m = master()
    png = io.BytesIO(); m.resize((256, 256), Image.LANCZOS).save(png, "PNG", optimize=True)
    entries = [(16, dib(m, 16)), (32, dib(m, 32)), (48, dib(m, 48)), (256, png.getvalue())]
    out = struct.pack("<HHH", 0, 1, len(entries)); off = 6 + 16 * len(entries); body = b""
    for n, data in entries:
        out += struct.pack("<BBBBHHII", n % 256, n % 256, 0, 0, 1, 32, len(data), off + len(body)); body += data
    ico = out + body
    logo = io.BytesIO(); m.resize((150, 150), Image.LANCZOS).save(logo, "PNG", optimize=True)
    return ico, logo.getvalue(), m


def verify(ico):
    im = Image.open(io.BytesIO(ico)); sizes = sorted(im.ico.sizes())
    assert sizes == [(16, 16), (32, 32), (48, 48), (256, 256)], sizes
    cnt, = struct.unpack_from("<H", ico, 4)
    for i in range(cnt):
        w, h, _, _, pl, bpp, size, off = struct.unpack_from("<BBBBHHII", ico, 6 + 16 * i)
        w = w or 256
        data = ico[off:off + size]
        assert len(data) == size
        if w == 256: assert data[:8] == b"\x89PNG\r\n\x1a\n"
        else:
            bs, bw, bh, bpl, bbpp, comp = struct.unpack_from("<IiiHHI", data, 0)
            assert (bs, bw, bh, bpl, bbpp, comp) == (40, w, w * 2, 1, 32, 0), (w, bs, bw, bh)
            assert len(data) == 40 + w * w * 4 + ((w + 31) // 32) * 4 * w
        im.ico.getimage((w, w)).load()


def wrap(b): s = base64.b64encode(b).decode(); return "\n".join(s[i:i + 76] for i in range(0, len(s), 76))


if __name__ == "__main__":
    ico, logo, m = build(); verify(ico)
    if len(sys.argv) > 1: m.save(sys.argv[1]); print("preview", sys.argv[1])
    p = Path(__file__).resolve().parent.parent / "res" / "make-icon.ps1"
    t = p.read_text(encoding="utf-8")
    t, n1 = re.subn(r"(\$icoB64 = @'\n).*?(\n'@)", lambda m_: m_.group(1) + wrap(ico) + m_.group(2), t, count=1, flags=re.S)
    t, n2 = re.subn(r"(\$logoB64 = @'\n).*?(\n'@)", lambda m_: m_.group(1) + wrap(logo) + m_.group(2), t, count=1, flags=re.S)
    assert n1 == n2 == 1
    p.write_text(t, encoding="utf-8", newline="\n")
    print("ico bytes", len(ico), "logo bytes", len(logo))
