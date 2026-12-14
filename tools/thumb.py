#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A synth's screen at half size for the deck: 240 x 240 PNG in, 120 x 120 RGB565 (little-endian) out.
   tools/thumb.py instruments/effin/screen_effin.png build/sim/cards/effin.thumb"""
import struct
import sys

from PIL import Image

src, dst = sys.argv[1], sys.argv[2]
im = Image.open(src).convert("RGB").resize((120, 120), Image.Resampling.BOX)
with open(dst, "wb") as f:
    for r, g, b in (im.get_flattened_data() if hasattr(im, "get_flattened_data") else im.getdata()):
        f.write(struct.pack("<H", (r >> 3) << 11 | (g >> 2) << 5 | b >> 3))
