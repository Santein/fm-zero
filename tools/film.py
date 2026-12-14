#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The README's film, docs/media/zerowave.mp4: Zerowave filmed by itself, headless (ZEROWAVE_FILM, --deck-film), every
synth on its real sound, with a line under the screen saying what the keys do, in Zerowave's own 5x7 letters.
   make && python3 tools/film.py [out.mp4]          (ffmpeg and Pillow; build/sim's zerowave)"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

from PIL import Image

ZW = Path(__file__).resolve().parent.parent
BIN = ZW / "build/sim/zerowave"
W, H, FPS, FS = 1920, 1080, 30, 44100
INK, PAPER, DIM, RULE = (14, 12, 11), (237, 228, 208), (112, 102, 90), (46, 41, 36)
SX, SY, SCALE = (W - 320 * 4) // 2, 96, 4           # the screen, four times over

# the font the device draws with, read off src/draw.c
F57 = [[int(b, 16) for b in re.findall(r"0x([0-9A-Fa-f]{2})", row)]
       for row in re.findall(r"\{(0x[^}]*)\}", (ZW / "src/draw.c").read_text().split("F57[64][5] = {", 1)[1].split("};")[0])]


def text(im, x, y, s, scale, colour):
    px = im.load()
    for ch in s.upper():
        c = ord(ch)
        if 32 <= c < 96:
            for col, bits in enumerate(F57[c - 32]):
                for row in range(7):
                    if bits >> row & 1:
                        for dy in range(scale):
                            for dx in range(scale):
                                px[x + col * scale + dx, y + row * scale + dy] = colour
        x += 6 * scale


def text_w(s, scale):
    return len(s) * 6 * scale - scale


def hexrgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


def card_accent(sid):
    m = re.search(r"^accent = (#[0-9a-fA-F]{6})", (ZW / f"cards/{sid}.card").read_text(), re.M)
    return hexrgb(m.group(1)) if m else PAPER


def backdrop(accent, line, keys, label):
    """the frame around the screen: the perforation, the synth's colour, and the line saying what to press"""
    im = Image.new("RGB", (W, H), INK)
    text(im, SX, 40, "ZEROWAVE", 4, PAPER)
    text(im, SX + text_w("ZEROWAVE ", 4), 40, label, 4, accent)
    for y in range(SY - 12, SY + 170 * SCALE + 12, 16):    # the stub's perforation, down both sides
        for x in (SX - 28, SX + 320 * SCALE + 20):
            im.paste(RULE, (x, y, x + 8, y + 8))
    im.paste(accent, (SX, SY + 170 * SCALE + 18, SX + 320 * SCALE, SY + 170 * SCALE + 24))
    y = SY + 170 * SCALE + 56
    if keys:
        kw = text_w(keys, 5) + 40
        im.paste(accent, (SX, y - 14, SX + kw, y + 49))
        text(im, SX + 20, y, keys, 5, INK)
        text(im, SX + kw + 30, y, line, 5, PAPER)
    else:
        text(im, SX, y, line, 5, PAPER)
    return im


# what is shown, in order: (synth, the keys, what they do, the script after the splash; times in ms from the start)
NOTE = dict(zip("C C# D D# E F F# G G# A A# B c c# d d#".split(), "A W S E D F T G Y H U J K O L P".split()))


def play(seq, t0, step):
    """a line of notes, one after the other: 'C E G c' at t0, step ms apart"""
    out, t = [], t0
    for n in seq.split():
        if n != "-":
            out += [f"{t} down {NOTE[n]}", f"{t + step - 40} up {NOTE[n]}"]
        t += step
    return out


def chord(notes, t0, t1):
    ks = [NOTE[n] for n in notes.split()]
    return [f"{t0 + i * 20} down {k}" for i, k in enumerate(ks)] + [f"{t1} up {k}" for k in ks]


def taps(key, t0, n, step):
    return [f"{t0 + i * step} tap {key}" for i in range(n)]


SHOTS = [
    ("effin", "A S D F G H J K", "THE LETTERS ARE THE KEYS",
     play("C - D# - F - F# F D# - C - - -", 1500, 170) + chord("C G c", 4300, 6600)),
    ("carpenterian", "SPACE", "PLAY: THE DRUMS START",
     chord("A c E", 1500, 3400) + ["1700 tap SPACE"] + chord("F A c", 3500, 5400) + chord("G B d", 5500, 7200)),
    ("citypop", "1 TO 0", "THE KNOBS. THE RIGHT SAYS WHICH",
     chord("F A c E", 1500, 7000) + taps("2", 2200, 8, 110) + taps("4", 3800, 10, 110) + taps("3", 5600, 6, 110)),
    ("cosmique", "Z TO M", "THE SYNTH'S PAGES",
     ["1600 tap SPACE"] + chord("D F A", 1500, 7000) + ["2600 tap X", "3800 tap C", "5000 tap V", "6200 tap Z"]),
    ("hollyjolly", "9  0", "THE SOUNDS",
     ["1500 tap 0"] + chord("C E G", 1600, 3500) + ["3600 tap 0", "3700 tap SPACE"] + chord("F A c", 3800, 7000)),
    ("gigique", "BACKSPACE", "HOLD: THE CHORD STAYS",
     chord("A c E", 1500, 2400) + ["1800 tap BKSP", "2600 tap SPACE"] + chord("F A c", 4600, 5000)),
    ("robotique", "CTRL  ALT", "AN OCTAVE DOWN, AN OCTAVE UP",
     ["1700 tap SPACE"] + play("C D# G c - G D# C", 1500, 260) + ["3700 tap CTRL"] + play("C D# G c - G D# C", 3800, 260)
     + ["5900 tap ALT"]),
    ("kilt", "FN + H", "EVERY KEY, ON ONE SCREEN",
     play("A - c d E - d c A - G - A - - -", 1500, 220) + ["4300 tap HELP", "6900 tap HELP"]),
    ("farter", "TAB", "LET ONE RIP",
     ["1500 tap TAB"] + play("C - - G - - E - c - -", 3000, 220) + ["6200 tap TAB"]),
    ("nastro", "BACKSPACE", "RECORDS A LOOP OF TAPE",
     ["1500 tap BKSP"] + play("C E G c G E", 1700, 300) + ["3700 tap BKSP"] + play("- - - d - c", 4200, 300)),
]
SHOT_MS = 7200
DECK = [("< >", "THE DECK: PICK A SYNTH. ENTER PLAYS IT")]


def run(args, **kw):
    subprocess.run(args, check=True, stdout=subprocess.DEVNULL, **kw)


def segment(tmp, name, frames_dir, wav, bg, n_frames, out):
    """the frames, four times over and pixel-sharp, on the backdrop; the sound cut to them"""
    bg.save(tmp / f"{name}_bg.png")
    audio = ["-f", "lavfi", "-t", f"{n_frames / FPS}", "-i", f"anullsrc=r={FS}:cl=stereo"] if not wav else \
        ["-t", f"{n_frames / FPS}", "-i", str(wav)]
    run(["ffmpeg", "-y", "-loglevel", "error", "-loop", "1", "-framerate", str(FPS), "-i", str(tmp / f"{name}_bg.png"),
         "-framerate", str(FPS), "-i", str(frames_dir / "f%05d.ppm"), *audio,
         "-filter_complex", f"[1:v]scale={320 * SCALE}:{170 * SCALE}:flags=neighbor[s];[0:v][s]overlay={SX}:{SY}:shortest=1,"
                            f"fade=in:0:8,fade=out:{n_frames - 8}:8[v]",
         "-map", "[v]", "-map", "2:a", "-frames:v", str(n_frames), "-c:v", "libx264", "-pix_fmt", "yuv420p",
         "-crf", "20", "-preset", "slow", "-af", "loudnorm=I=-16:TP=-1.5:LRA=11", "-c:a", "aac", "-b:a", "160k", "-ar", str(FS), str(out)])


def title_frames(d, n, draw):
    d.mkdir()
    im = Image.new("RGB", (320, 170), INK)
    draw(im)
    for i in range(n):
        im.save(d / f"f{i:05d}.ppm")


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else ZW / "docs/media/zerowave.mp4"
    tmp = Path(tempfile.mkdtemp(prefix="zwfilm"))
    # the synths that are out (instruments/), not those built from local/: a root of their own for the deck
    root = tmp / "root"
    for sub in ("mods", "cards"):
        (root / sub).mkdir(parents=True)
    for d in sorted((ZW / "instruments").iterdir()):
        shutil.copy(ZW / f"build/sim/mods/{d.name}.so", root / "mods")
        for ext in ("card", "thumb"):
            shutil.copy(ZW / f"build/sim/cards/{d.name}.{ext}", root / "cards")
    shots = [s for s in SHOTS if (ZW / "instruments" / s[0]).is_dir()]
    env = dict(os.environ, ZEROWAVE_ROOT=str(root))
    parts = []

    # the title: the program's own deck, as it opens
    def opening(im):
        icon = Image.open(ZW / "assets/zerowave.png").convert("RGB").resize((100, 100), Image.Resampling.NEAREST)
        im.paste(icon, (20, 35))
        text(im, 140, 50, "ZEROWAVE", 3, PAPER)
        text(im, 140, 85, "FM-1 SYNTHS, NATIVE", 1, DIM)
        text(im, 140, 97, "ON THE CARDPUTERZERO", 1, DIM)
        text(im, 140, 115, f"{len(shots)} OF THEM", 1, (255, 90, 40))
    title_frames(tmp / "t", 3 * FPS, opening)
    segment(tmp, "title", tmp / "t", None, backdrop(PAPER, "AN M5STACK CARDPUTERZERO, A KEYBOARD AND A SPEAKER", "", ""),
            3 * FPS, tmp / "p00.mp4")
    parts.append(tmp / "p00.mp4")

    # the deck, flipped through, then a synth picked
    for i, (keys, line) in enumerate(DECK):
        script = tmp / f"deck{i}.script"
        if i == 0:
            body = [f"{600 + j * 480} tap RIGHT" for j in range(len(shots) - 1)] + [f"{600 + len(shots) * 480} end"]
            n = (600 + len(shots) * 480) * FPS // 1000
        else:
            body = ["400 tap RIGHT", "2200 end"]
            n = 2200 * FPS // 1000
        script.write_text("\n".join(body) + "\n")
        (tmp / f"deck{i}").mkdir()
        run([str(BIN), "--deck-film", str(script), str(tmp / f"deck{i}")], env=env)
        segment(tmp, f"deck{i}", tmp / f"deck{i}", None, backdrop(PAPER, line, keys, ""), n, tmp / f"p0{i + 1}.mp4")
        parts.append(tmp / f"p0{i + 1}.mp4")

    # every synth, played
    for i, (sid, keys, line, body) in enumerate(shots):
        d = tmp / sid
        d.mkdir()
        script = tmp / f"{sid}.script"
        body = sorted(body, key=lambda l: int(l.split()[0]))
        script.write_text("\n".join(body + [f"{SHOT_MS} end"]) + "\n")
        title = re.search(r"^title = (.*)$", (ZW / f"cards/{sid}.card").read_text(), re.M).group(1)
        run([str(BIN), "--render", sid, str(script), str(tmp / f"{sid}.wav")],
            env=dict(env, ZEROWAVE_FILM=str(d), XDG_DATA_HOME=str(tmp / "data")))
        segment(tmp, sid, d, tmp / f"{sid}.wav", backdrop(card_accent(sid), line, keys, title), SHOT_MS * FPS // 1000,
                tmp / f"p{i + 10:02d}.mp4")
        parts.append(tmp / f"p{i + 10:02d}.mp4")
        print(sid)

    # the end: where to get it
    def closing(im):
        text(im, 20, 30, "ZEROWAVE", 3, PAPER)
        text(im, 20, 70, "GITHUB.COM/SANTEIN/ZEROWAVE", 1, (255, 90, 40))
        text(im, 20, 92, "ONE LINE OVER SSH, ONE IN THE", 1, DIM)
        text(im, 20, 104, "CARDPUTER'S TERMINAL, AND IT IS", 1, DIM)
        text(im, 20, 116, "IN THE MENU", 1, DIM)
    title_frames(tmp / "e", 4 * FPS, closing)
    segment(tmp, "end", tmp / "e", None, backdrop(PAPER, "FREE, GPL-3.0. THE SYNTHS ARE FM1-DOCK MODULES", "", ""),
            4 * FPS, tmp / "p99.mp4")
    parts.append(tmp / "p99.mp4")

    (tmp / "list.txt").write_text("".join(f"file '{p}'\n" for p in parts))
    out.parent.mkdir(parents=True, exist_ok=True)
    run(["ffmpeg", "-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", str(tmp / "list.txt"), "-c", "copy",
         "-movflags", "+faststart", str(out)])
    shutil.rmtree(tmp)
    print(f"-> {out}")


if __name__ == "__main__":
    main()
