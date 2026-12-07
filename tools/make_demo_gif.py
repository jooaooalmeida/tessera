"""Writes examples/assets/orbit.gif: a small looping animation the demo shows with ts::image.

    python tools/make_demo_gif.py

No dependencies: a minimal GIF89a writer with "uncompressed" LZW (a clear code every 250 codes keeps
every code 9 bits wide), which any decoder reads."""
import math, os, struct

W = H = 64
FRAMES = 20
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# palette: background, then a ramp from deep teal to the demo's emerald accent
bg = (21, 22, 26)
pal = [bg]
for i in range(1, 256):
    t = i / 255.0
    pal.append((int(21 + (16 - 21) * t + 0 * t), int(22 + (185 - 22) * t), int(26 + (129 - 26) * t)))


def frame_pixels(f):
    px = bytearray(W * H)
    cx, cy = W / 2, H / 2
    for k in range(8):   # eight dots on a ring, the bright one chasing around
        a = (k / 8.0 + f / FRAMES) * 2 * math.pi
        x, y = cx + math.cos(a) * 20, cy + math.sin(a) * 20
        level = 255 - k * 28
        r = 6 - k * 0.4
        for yy in range(int(y - r - 1), int(y + r + 2)):
            for xx in range(int(x - r - 1), int(x + r + 2)):
                if 0 <= xx < W and 0 <= yy < H:
                    d = math.hypot(xx + 0.5 - x, yy + 0.5 - y)
                    if d <= r:
                        cov = max(0.0, min(1.0, r - d))
                        v = int(level * cov)
                        if v > px[yy * W + xx]:
                            px[yy * W + xx] = v
    return px


def lzw(data):
    """9-bit codes, a clear code before every 250 literals: valid LZW that never grows the code size."""
    clear, end = 256, 257
    out, acc, nbits = bytearray(), 0, 0

    def put(code):
        nonlocal acc, nbits
        acc |= code << nbits
        nbits += 9
        while nbits >= 8:
            out.append(acc & 0xFF)
            acc >>= 8
            nbits -= 8

    for i, b in enumerate(data):
        if i % 250 == 0:
            put(clear)
        put(b)
    put(end)
    if nbits:
        out.append(acc & 0xFF)
    blocks = bytearray()
    for i in range(0, len(out), 255):
        chunk = out[i:i + 255]
        blocks += bytes([len(chunk)]) + chunk
    return bytes([8]) + bytes(blocks) + b"\x00"


gif = bytearray(b"GIF89a")
gif += struct.pack("<HHBBB", W, H, 0xF7, 0, 0)   # global colour table of 256 entries
for c in pal:
    gif += bytes(c)
gif += b"\x21\xFF\x0BNETSCAPE2.0\x03\x01\x00\x00\x00"   # loop forever
for f in range(FRAMES):
    gif += b"\x21\xF9\x04\x00" + struct.pack("<H", 5) + b"\x00\x00"   # 50 ms per frame
    gif += b"\x2C" + struct.pack("<HHHHB", 0, 0, W, H, 0)
    gif += lzw(frame_pixels(f))
gif += b"\x3B"

out = os.path.join(root, "examples", "assets", "orbit.gif")
os.makedirs(os.path.dirname(out), exist_ok=True)
open(out, "wb").write(gif)
print(out, len(gif), "bytes")
