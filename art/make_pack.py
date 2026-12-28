"""Puts all pictures into one file, which better_preview.asi reads: python art/make_pack.py <folder of pictures> <result.pack>

VISE takes 256 files in a package; there are thousands of pictures. The file: "BPP1", u32 count, then for each picture, in the order of
their names: the name (24 bytes, filled up with zeros), u16 width, u16 height, u32 where its data starts, u32 how long it is.
Its data is one zlib stream: 256 colours (r, g, b, a), then one byte for each pixel.
"""
import struct
import sys
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
from PIL import Image

MAGIC, ENTRY = b"BPP1", struct.Struct("<24sHHII")

def data(path):
    """A picture's size and its data."""
    with Image.open(path) as im:
        if im.mode == "P":
            im.apply_transparency(); colours = np.array(im.getpalette("RGBA"), np.uint8); pixels = np.asarray(im)
            if int(pixels.max()) * 4 >= len(colours): raise SystemExit(f"{path.name}: a pixel without a colour")
            return im.size, zlib.compress(colours.tobytes().ljust(1024, b"\0") + pixels.tobytes(), 9)
        rgba = np.asarray(im.convert("RGBA")).astype(int)
        for step in range(1, 9):  # the drawn cap has more tones than 256: round them until they fit, 2 of 255 at step 5
            near = np.minimum(255, (rgba + step // 2) // step * step); near[rgba == 255] = 255
            colours, pixels = np.unique(near.astype(np.uint8).reshape(-1, 4), axis=0, return_inverse=True)
            if len(colours) <= 256: break
        else: raise SystemExit(f"{path.name}: too many colours")
        if step > 1: print(f"{path.name}: tones rounded to steps of {step}")
        pixels = pixels.astype(np.uint8)
        return im.size, zlib.compress(colours.tobytes().ljust(1024, b"\0") + pixels.tobytes(), 9)

def write(pictures, result):
    pictures = sorted(pictures, key=lambda p: p.stem.encode()); at = len(MAGIC) + 4 + ENTRY.size * len(pictures); index, body = [], []
    with ThreadPoolExecutor(4) as pool: packs = list(pool.map(data, pictures))
    for p, ((w, h), packed) in zip(pictures, packs):
        name = p.stem.encode()
        if len(name) > 23: raise SystemExit(f"{p.name}: the name is too long")
        index.append(ENTRY.pack(name, w, h, at, len(packed))); body.append(packed); at += len(packed)
    if len({e[:24] for e in index}) != len(index): raise SystemExit("two pictures have one name")
    result = Path(result); result.parent.mkdir(parents=True, exist_ok=True); part = result.with_suffix(".part")
    part.write_bytes(b"".join([MAGIC, struct.pack("<I", len(index)), *index, *body])); part.replace(result)
    print(f"{result.name}: {len(index)} pictures, {at / 2**20:.1f} MB")

if __name__ == "__main__":
    write(Path(sys.argv[1]).glob("*.png"), sys.argv[2])
