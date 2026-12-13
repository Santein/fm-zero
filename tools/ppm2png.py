#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The card's screens from `zerowave --render` (PPM) as PNGs beside them, three times the size, pixels kept square.
   tools/ppm2png.py build/check/effin/*.ppm"""
import os
import sys

from PIL import Image

for path in sys.argv[1:]:
    im = Image.open(path)
    im.resize((im.width * 3, im.height * 3), Image.Resampling.NEAREST).save(os.path.splitext(path)[0] + ".png")
    os.remove(path)
