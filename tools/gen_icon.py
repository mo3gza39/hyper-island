#!/usr/bin/env python3
"""Offline generator for the embedded icon bytes in res/make-icon.ps1 (needs Pillow + numpy; NOT run by the build).

Builds a spec-conformant ICO (16/32/48 = 32-bit BMP DIB with doubled biHeight + zero AND mask, 256 = PNG,
exactly the layout resource compiler RC accepts) plus a 150x150 logo PNG, re-parses them to verify, and
rewrites the two base64 blocks in res/make-icon.ps1.   Usage: python3 tools/gen_icon.py
"""
import base64, io, re, struct, sys

import numpy as np
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFilter

M = 1024  # master size


# Flux Island logo: an iOS-style squircle tile (deep night gradient with soft color light) holding a
# black glass "island" capsule whose rim glows in the Siri gradient (blue, violet, pink, orange), with a
# small Siri orb inside -- the same light the island shows when it opens.
SIRI = [(10, 132, 255), (175, 92, 255), (255, 64, 122), (255, 153, 46), (10, 132, 255)]


def conic(cx, cy, rot=0.0):
    """RGB float image whose hue sweeps the Siri stops around (cx, cy)."""
    yy, xx = np.mgrid[0:M, 0:M].astype(np.float32)
    t = ((np.arctan2(yy - cy, xx - cx) + rot) / (2 * np.pi)) % 1.0
    stops = np.array(SIRI, np.float32) / 255.0
    pos = np.linspace(0.0, 1.0, len(stops))
    return np.stack([np.interp(t, pos, stops[:, c]) for c in range(3)], -1)


def squircle_mask(margin, n=5.0, ss=2):
    """Anti-aliased superellipse |x|^n + |y|^n <= 1 (Apple's continuous-corner tile)."""
    N = M * ss
    yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
    h = (N - 2 * margin * ss) / 2.0
    u, v = np.abs(xx - N / 2 + 0.5) / h, np.abs(yy - N / 2 + 0.5) / h
    inside = ((u ** n + v ** n) <= 1.0).astype(np.float32)
    return Image.fromarray((inside * 255).astype(np.uint8)).resize((M, M), Image.LANCZOS)


def capsule_mask(box, grow=0):
    m = Image.new("L", (M * 2, M * 2), 0)
    x0, y0, x1, y1 = [2 * v for v in box]
    g = 2 * grow
    ImageDraw.Draw(m).rounded_rectangle((x0 - g, y0 - g, x1 + g, y1 + g), (y1 - y0) // 2 + g, fill=255)
    return m.resize((M, M), Image.LANCZOS)


def over(dst, rgb, alpha):
    """Composite rgb (HxWx3 float) with alpha (HxW float 0..1) over dst (HxWx4 float, premultiplied-free)."""
    a = alpha[..., None]
    dst[..., :3] = rgb * a + dst[..., :3] * (1 - a)
    dst[..., 3:] = a + dst[..., 3:] * (1 - a)


def arr(mask): return np.asarray(mask, np.float32) / 255.0


def master():
    img = np.zeros((M, M, 4), np.float32)
    yy, xx = np.mgrid[0:M, 0:M].astype(np.float32) / M
    # tile: night gradient + two soft color lights (blue top-left, magenta bottom-right)
    bg = np.stack([0.075 - 0.05 * yy, 0.075 - 0.05 * yy, 0.13 - 0.07 * yy], -1)
    for (cx, cy, r, col, k) in ((0.18, 0.10, 0.62, (0.10, 0.45, 1.0), 0.55), (0.92, 0.95, 0.60, (0.85, 0.20, 0.75), 0.45)):
        d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) / r
        w = np.clip(1 - d, 0, 1) ** 2 * k
        bg = bg * (1 - w[..., None]) + np.array(col, np.float32) * w[..., None]
    tile = squircle_mask(36)
    img[..., :3] = bg          # paint opaque; the tile shape is applied once, as alpha, at the end
    img[..., 3] = 1.0
    # faint glass rim on the tile
    rim = arr(tile) - arr(tile.filter(ImageFilter.MinFilter(9)))
    over(img, np.ones((M, M, 3), np.float32), np.clip(rim, 0, 1) * 0.22)

    pill = (150, 392, 874, 632)                    # the island capsule
    cx, cy = 512, 512
    hue = conic(cx, cy, rot=0.6)
    # outer Siri glow: blurred ring around the capsule
    ring = Image.fromarray(np.clip((arr(capsule_mask(pill, 22)) - arr(capsule_mask(pill, -4))) * 255, 0, 255).astype(np.uint8))
    over(img, hue, arr(ring.filter(ImageFilter.GaussianBlur(34))) * 0.95)
    over(img, hue, arr(ring.filter(ImageFilter.GaussianBlur(12))) * 0.55)
    # capsule body: black glass with a top sheen
    body = arr(capsule_mask(pill))
    shade = np.stack([0.02 + 0.10 * (1 - yy)] * 3, -1)
    over(img, shade, body)
    sheen = Image.new("L", (M, M), 0)
    ImageDraw.Draw(sheen).rounded_rectangle((pill[0] + 40, pill[1] + 14, pill[2] - 40, pill[1] + 96), 44, fill=255)
    over(img, np.ones((M, M, 3), np.float32), arr(sheen.filter(ImageFilter.GaussianBlur(18))) * body * 0.10)
    # crisp gradient rim
    edge = np.clip(arr(capsule_mask(pill, 7)) - body, 0, 1)
    over(img, hue, edge)
    # Siri orb inside the island (left) + its glow
    ox, oy, orad = 300, 512, 74
    orb = Image.new("L", (M, M), 0)
    ImageDraw.Draw(orb).ellipse((ox - orad, oy - orad, ox + orad, oy + orad), fill=255)
    ohue = conic(ox, oy, rot=2.2)
    over(img, ohue, arr(orb.filter(ImageFilter.GaussianBlur(26))) * 0.85)
    over(img, ohue, arr(orb))
    core = Image.new("L", (M, M), 0)
    ImageDraw.Draw(core).ellipse((ox - 34, oy - 34, ox + 34, oy + 34), fill=255)
    over(img, np.ones((M, M, 3), np.float32), arr(core.filter(ImageFilter.GaussianBlur(16))) * 0.75)
    # three white level bars (right): the island is alive
    bars = Image.new("L", (M, M), 0)
    for i, h in enumerate((64, 128, 92)):
        x = 600 + i * 70
        ImageDraw.Draw(bars).rounded_rectangle((x, 512 - h // 2, x + 38, 512 + h // 2), 19, fill=255)
    over(img, np.ones((M, M, 3), np.float32), arr(bars) * 0.95)
    # clip everything (including the glow) to the tile
    img[..., 3] *= arr(tile)
    return Image.fromarray(np.clip(img * 255 + 0.5, 0, 255).astype(np.uint8), "RGBA")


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
