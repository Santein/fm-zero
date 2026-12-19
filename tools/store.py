#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The CardputerZero Store's pictures for FM-Zero, from `make check`'s screens: store/icon.png (256 x 256) and
store/screenshots/*.png (320 x 170, the screen's own pixels). app-builder.json's "store" section points at them.
   make check && python3 tools/store.py"""
import subprocess
import sys
from pathlib import Path

from PIL import Image

ZW = Path(__file__).resolve().parent.parent
CHECK = ZW / "build/check"
# what the store shows, in order: the deck, then synths each showing something else
SHOTS = [("deck", "deck.png"), ("effin", "effin/amp.png"), ("getintherobot", "getintherobot/chord.png"),
         ("kilt", "kilt/keys.png"), ("hollyjolly", "hollyjolly/chord.png"), ("pazziate", "pazziate/chord.png")]


def main():
    out = ZW / "store/screenshots"
    out.mkdir(parents=True, exist_ok=True)
    for name, src in SHOTS:
        im = Image.open(CHECK / src).convert("RGB")
        im.resize((320, 170), Image.Resampling.NEAREST).save(out / f"{name}.png", optimize=True)
    subprocess.run([sys.executable, str(ZW / "tools/icon.py"), str(ZW / "store/icon.png"), "256"], check=True)
    print(f"-> store/icon.png, {len(SHOTS)} screenshots in store/screenshots")


if __name__ == "__main__":
    main()
