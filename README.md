<h1 align="center">ZEROWAVE</h1>

<p align="center"><b>The M-VAVE FM-1's synths as native programs for the M5Stack CardputerZero, played from its own keyboard.</b></p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-GPL--3.0--only-blue" alt="Licence: GPL-3.0-only"></a>
  <img src="https://img.shields.io/badge/runs%20on-CardputerZero%20(Linux%2C%20arm64)-ff5a28" alt="Runs on the CardputerZero">
  <img src="https://img.shields.io/badge/simulator-macOS%20%C2%B7%20Linux%20(SDL3)-black" alt="Simulator on macOS and Linux">
</p>

<p align="center">
  <img src="docs/media/effin.png" alt="EFFIN GUITARS on Zerowave: the synth's own screen on the left, Zerowave's stub on the right with the AMP page open">
</p>

Zerowave is [Emuwave](https://github.com/Santein/emuwave)'s pocket sibling. Emuwave boots the FM-1's real firmware in
an emulator; the CardputerZero's quad Cortex-A53 at 1 GHz could not keep that up, so Zerowave does it the other way
round: each synth's own C source, an [fm1-dock](https://github.com/joakimeriksson/fm1-dock) module, is built for the
CardputerZero's Linux and run on a small host that gives it what fm1-dock's firmware does. The synth's code and its
screen are untouched: what it renders is what it renders on an FM-1 (checked against the emulator: same partials,
same spectrum), at a few percent of one of the four cores.

What is Zerowave's own is the face around it. The FM-1 has a square screen, a panel of knobs and 27 keys; the
CardputerZero has a 320 x 170 strip and a 46-key keyboard. So every synth is a **card**: its own screen on the left,
brought to 170 x 170, a perforation, then the **stub**: the synth's name and sound, its pages on Z to M with the one
open lit, its four knobs on the number keys with a light that follows each turn, and the keyboard as a strip of
punched holes, one punched for every note held. Hold **SYM** and the whole keyboard is drawn, with what every key
does in that synth.

<p align="center">
  <img src="docs/media/keys.png" alt="SYM held: the CardputerZero's keyboard drawn with what each key does in EFFIN GUITARS">
</p>

## The synths

| Synth | By | What |
| --- | --- | --- |
| **[EFFIN GUITARS](https://github.com/Santein/fm1-effin)** | Emuwave | An electric guitar: six plucked strings, real pickups, a pedalboard, a two-stage amp and a cab |

More to come: every [Emuwave instrument](https://github.com/Santein/emuwave#emuwaves-own-instruments) and the
synths of fm1-dock's catalog.

## Playing it

| Keys | |
| --- | --- |
| `A W S E D F T G Y H U J K O L P` | the notes, C to D# above the next C: the white keys on the A row, the black ones above them |
| `1 2` `3 4` `5 6` `7 8` | KNOB1 to KNOB4, down and up. Held, they keep turning, faster after a second; with `SHIFT`, five clicks a step |
| `9 0` | PRESETS, down and up |
| `FN` + `1 2` / `3 4` | SELECT / ALGORITHM, down and up |
| `Z X C V B N M` | the synth's pages (its EDIT, SEQ, GLO ... buttons, named on its card) |
| `CTRL` `ALT` | octave down, up |
| `SPACE` `BKSP` `ENTER` `TAB` | PLAY, REC, SAVE, SEL: what each does in the synth is on the key map |
| `ESC` | HOME; held a second, back to the deck |
| `SYM` held | the key map |
| `FN` + `S D` | volume |

`zerowave` opens the **deck**: one synth a card, left and right (or `Z` `C`) to deal the next, `ENTER` to play it.
`zerowave effin` opens a synth directly. What a synth saves (its settings, its user presets) is kept in
`~/.local/share/zerowave/<synth>/`.

On a computer the simulator takes the same keys by position: Option is `ALT`, Command is `FN`, the key left of 1 is
`SYM`.

## Installing it

From a build (below), copy the package to the CardputerZero and install it with apt:

```sh
scp dist/zerowave_0.1.0_arm64.deb <user>@<cardputer>:
ssh <user>@<cardputer> sudo apt install ./zerowave_0.1.0_arm64.deb
```

Zerowave then appears in the launcher. It needs to read `/dev/input` and write `/dev/fb0`: the user the launcher runs
it as should be in the `input` and `video` groups.

## Building it

```sh
git clone --recurse-submodules https://github.com/Santein/zerowave
cd zerowave
make            # the simulator: build/sim/zerowave (needs SDL3: brew install sdl3)
make check      # every synth played headless from tests/: a WAV and the card's screens in build/check
make deb        # the CardputerZero's build and its package, dist/zerowave_<version>_arm64.deb (needs Docker)
```

`make cp0` builds for the device in a `debian:trixie` arm64 container, the CardputerZero's own Debian, so the
binaries link against what is on it. `zerowave --render <synth> <script> <out.wav> [dir]` plays a script without a
screen or a sound card, as fast as it renders (`tests/effin.script` shows the commands).

## How it works

| | |
| --- | --- |
| `src/host.c` | fm1-dock's service table (`hb_host_t`): the module's 240 x 240 screen with fm1-dock's own drawing and font, its settings and banks as files, the time, one core |
| `src/shell.c` | the card: Zerowave's face for a synth and its keys |
| `src/library.c` | the deck |
| `src/draw.c` | Zerowave's drawing: a 5 x 7 font, rules, perforations, and the synth's screen brought to 170 x 170 by area averaging |
| `src/plat_cp0.c` | the CardputerZero: fbdev, evdev (grabbed while it runs), ALSA in 256-frame periods |
| `src/plat_sdl.c` | the simulator, on SDL3 |
| `cards/<synth>.card` | what Zerowave knows of a synth that its module does not say: its pages, its knobs' names, its colour |
| `instruments/<synth>` | the synth's own repository, a submodule |

A module is built as a shared object whose one export is its descriptor (`hb_module`), with the flags fm1-dock builds
it with where they matter (single-precision floats, no fused multiply-adds). Its `render()` runs in the sound thread
and nothing else of it at the same time, as in the FM-1's audio interrupt; `draw()` runs beside it, as on the FM-1.

## Adding a synth

1. `git submodule add <its repository> instruments/<id>` (its `.c` files at the top, as fm1-dock modules have them)
2. `cards/<id>.card`: its title, colour and pages (see `cards/effin.card`)
3. `tests/<id>.script`, and `<id>` in the Makefile's `SYNTHS`
4. `make check`, and look at what it rendered

## Status

Built and checked on the simulator and headless, in macOS and in arm64 Linux. Not yet run on a CardputerZero: the
keyboard's `SYM` and `FN` key codes are a guess (`ZEROWAVE_KEYS=1 zerowave` prints every code read), and so is the
framebuffer's format (it takes 16 or 32 bits, either way round). Reports from the device are welcome.

## Credits and licences

Zerowave is GPL-3.0-only (`LICENSE`). It builds on [fm1-dock](https://github.com/joakimeriksson/fm1-dock)
(GPL-3.0-only, Joakim Eriksson and its contributors): its module interface, `hb_module.h`, and its drawing and font
(`gfx.c` by Leo Kuroshita, Hügelton Instruments; Terminus) are what `host.c` gives a module. Each synth keeps its
own licence and author, in its own repository under `instruments/`.

"M-VAVE" and "FM-1" are M-VAVE's names; "M5Stack" and "CardputerZero" are M5Stack's. Zerowave is not affiliated with,
made or endorsed by either.
