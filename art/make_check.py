"""Draws font/check_<height>.png, the checkmark of the outfit tile, once for every size it is shown at: python art/make_check.py

VISE scales pictures without smoothing them, so the script picks the nearest height and draws it as it is, on whole pixels.
The shape is Better Shopping's: a white tick, 90 x 76, with a black edge.
"""
from pathlib import Path

import numpy as np
from PIL import Image

HEIGHTS = (17, 22, 26, 29, 35, 38, 43, 52, 69)  # 0.024 of a screen 720, 900, 1080, 1200, 1440, 1600, 1800, 2160 and 2880 pixels high
POINTS, WHITE, BLACK = ((14.4, 39.2), (35.8, 61.6), (75.4, 14.4)), 7.3, 14.0  # the tick's corners and how far its colours reach
FINE, SOFT = 8, 0.9  # samples a pixel, and over how many pixels an edge fades: hard black on white shows its steps


def tick(height):
    k = 76 / height; width = round(90 / k); n = FINE
    y, x = (np.mgrid[0:height * n, 0:width * n].astype(np.float32) + 0.5) * k / n
    far = np.full(x.shape, 1e9, np.float32)
    for (ax, ay), (bx, by) in zip(POINTS, POINTS[1:]):
        t = np.clip(((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / ((bx - ax) ** 2 + (by - ay) ** 2), 0, 1)
        far = np.minimum(far, np.hypot(x - ax - t * (bx - ax), y - ay - t * (by - ay)))
    small = lambda reach: np.clip((reach - far) / (SOFT * k) + 0.5, 0, 1).reshape(height, n, width, n).mean(axis=(1, 3))
    alpha, white = small(BLACK - 0.45 * k), small(WHITE)
    grey = np.divide(white, alpha, out=np.zeros_like(white), where=alpha > 0)
    return Image.fromarray((np.dstack([grey, grey, grey, alpha]) * 255 + 0.5).astype("uint8"), "RGBA")


if __name__ == "__main__":
    for h in HEIGHTS:
        tick(h).save(Path(__file__).resolve().parent.parent / f"font/check_{h}.png", optimize=True)
