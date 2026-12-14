#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Zerowave's launcher icon (assets/zerowave.png, 100 x 100): a card, its stub torn along a perforation, and a wave
punched across it, hole by hole, as the shell punches the notes held.
   tools/icon.py assets/zerowave.png            the launcher's, 100 px
   tools/icon.py docs/media/icon.png 512        the README's"""
import math
import sys

from PIL import Image, ImageDraw

INK, PAPER, DIM, HOLE, ACCENT = (14, 12, 11), (237, 228, 208), (46, 41, 36), (30, 27, 24), (255, 90, 40)
SIZE = int(sys.argv[2]) if len(sys.argv) > 2 else 100
S = 4 * SIZE // 100                     # drawn at four times the size, brought down: the holes' edges stay soft
im = Image.new("RGBA", (100 * S, 100 * S), (0, 0, 0, 0))
d = ImageDraw.Draw(im)
d.rounded_rectangle((4 * S, 4 * S, 96 * S, 96 * S), radius=14 * S, fill=INK)
for y in range(12, 90, 6):              # the perforation
    d.rectangle((70 * S, y * S, 72 * S - 1, (y + 2) * S - 1), fill=DIM)
cols, rows = 11, 11
levels = [round((rows - 1) / 2 - math.sin(c / cols * 2 * math.pi) * 3.6) for c in range(cols + 1)]
for c in range(cols):                   # the grid of holes, the wave punched through it (and the holes between two
    a, b = levels[c], levels[c + 1]     # columns where it jumps, so it reads as one line)
    lo, hi = min(a, (a + b) // 2), max(a, (a + b) // 2)
    for r in range(rows):
        x, y = 12 + c * 5, 14 + r * 6.5
        hit = lo <= r <= hi
        d.rectangle((x * S, y * S, (x + 3.5) * S - 1, (y + 4.5) * S - 1), fill=PAPER if hit else HOLE)
d.rectangle((78 * S, 20 * S, 88 * S, 30 * S), fill=ACCENT)    # the stub: one key, punched
for k, y in enumerate((38, 46, 54, 62, 70, 78)):
    d.rectangle((78 * S, y * S, (78 + (10 if k % 2 else 7)) * S, (y + 3) * S - 1), fill=DIM)
im.resize((SIZE, SIZE), Image.Resampling.LANCZOS).save(sys.argv[1])
