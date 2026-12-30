<p align="center">
  <img src="docs/media/icon.png" width="128" alt="FM-Zero's icon: a dark card with a wave punched across it, hole by hole, and an orange stub">
</p>

<h1 align="center">FM-Zero</h1>

<p align="center"><b>Nineteen synthesizers in your pocket: the M-VAVE FM-1's synths, running natively on the M5Stack CardputerZero and played from its own keyboard.</b></p>

<p align="center">
  <a href="https://github.com/Santein/fm-zero/releases/latest"><b>⬇ Download for the CardputerZero</b></a> ·
  <a href="#install-it-on-the-cardputerzero"><b>Install it in two lines</b></a> ·
  <a href="#the-synths"><b>The synths</b></a> ·
  <a href="#playing-it"><b>The keys</b></a>
</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-GPL--3.0--only-blue" alt="Licence: GPL-3.0-only"></a>
  <img src="https://img.shields.io/badge/runs%20on-CardputerZero%20(Debian%2C%20arm64)-ff5a28" alt="Runs on the CardputerZero">
  <img src="https://img.shields.io/badge/synths-19-e8333a" alt="Nineteen synths">
  <img src="https://img.shields.io/badge/simulator-macOS%20%C2%B7%20Linux%20(SDL3)-black" alt="Simulator on macOS and Linux">
</p>

https://github.com/user-attachments/assets/9d5e43d2-165b-443f-a715-1f4672c047f7

*FM-Zero filmed itself for the video above (`tools/film.py`): every frame is what the CardputerZero's screen shows,
every sound what its speaker plays. Nothing was filmed off a device and nothing was touched up.*

## What it is

The M-VAVE FM-1 is a little synthesizer whose firmware can be extended with
[fm1-dock](https://github.com/joakimeriksson/fm1-dock): small modules in C, each a whole instrument with its own
screen. [Emuwave](https://github.com/Santein/emuwave) plays those modules by emulating the FM-1's chip, and its own
instruments are among them.

The M5Stack CardputerZero is a pocket computer: a 320 x 170 screen, a 46-key keyboard, a speaker, and Linux on a
quad-core arm64. Emulating the FM-1 on it would be too slow. So FM-Zero takes each synth's own C source and builds
it for the CardputerZero, then runs it on a small host that gives it everything the FM-1's firmware would: a screen,
the time, its saved settings, a sound thread. The synth's code is not changed: what it plays here is what it plays
on an FM-1 (checked against the emulator: the same partials, the same spectrum), and it costs 6 to 16% of one of the
four cores. Hence the name: the FM-1's synths, on the Zero.

What is new is the face around it. The FM-1 has a square screen, a panel of knobs and 27 keys; the CardputerZero has
a long strip of a screen and a typewriter keyboard. So in FM-Zero every synth is a **card**:

<p align="center">
  <img src="docs/media/effin.png" width="720" alt="EFFIN GUITARS on FM-Zero: the synth's own screen on the left, FM-Zero's stub on the right with the AMP page open and its four knobs named">
</p>

- on the left, **the synth's own screen**, exactly as it draws it, brought down to 170 x 170;
- a **perforation**, where the stub would tear off;
- on the right, **the stub**: the synth's name and the sound playing; its pages on the keys `Z` to `M`, the open
  one lit; its four knobs on the number keys, with a light that follows each turn; and at the bottom the keyboard
  as a strip of holes, punched for every note you hold.

Press **`FN` + `H`** at any time and the whole keyboard is drawn, with what every key does in that synth:

<p align="center">
  <img src="docs/media/keys.png" width="720" alt="FN + H: the CardputerZero's keyboard drawn on screen, with what each key does in EFFIN GUITARS">
</p>

## Install it on the CardputerZero

FM-Zero is in the **CardputerZero Store**: on the CardputerZero, open the Store, search for **FM-Zero** (or its
code **`FMZR`**) and install it. It lands in the launcher, with its icon, next to the other apps.

Without the Store, you need nothing but the CardputerZero, connected to Wi-Fi. On it, open the
**CLI** app (the terminal, in the launcher) and type these two lines, pressing `ENTER` after each:

```sh
wget https://github.com/Santein/fm-zero/releases/latest/download/fm-zero_arm64.deb
sudo apt install ./fm-zero_arm64.deb
```

The second line asks for the CardputerZero's password (the one you log in with). When it is done, leave the CLI
(type `exit`): **FM-Zero** is in the launcher, with its icon, next to the other apps. Open it.

- **To update it**, run the same two lines again: the latest version replaces the one you have.
- **To remove it**: `sudo apt remove fm-zero`. What the synths saved (your presets) stays in
  `~/.local/share/fm-zero/` until you delete it.

<details>
<summary><b>From a computer, over SSH</b> (for developers, or to install a build of your own)</summary>

From a checkout of this repository (see [Building it](#building-it)), with your CardputerZero reachable over SSH:

```sh
tools/cp0-install.sh cardputer        # the SSH host as in your ~/.ssh/config
```

It builds for the device if needed, then copies the program, its synths and their cards to `~/.local/opt/fm-zero`
on the CardputerZero, without root: an update is the same command. The first time, it prints the one command to run
on the device to put FM-Zero in the launcher:

```sh
sudo sh ~/.local/opt/fm-zero/fm-zero-launch --install
```

Or copy `dist/fm-zero_<version>_arm64.deb` (from `make deb`) over and `sudo apt install` it, as above.
</details>

## Playing it

FM-Zero opens on **the deck**: one synth a card, with its picture, its name and what it is.

<p align="center">
  <img src="docs/media/deck.png" width="720" alt="The deck: BOLLICINE's card, its screen, its name in pink and what it is">
</p>

`LEFT` and `RIGHT` (`FN` + `Z` and `FN` + `C`, or simply `Z` and `C`, or `A` and `D`) deal the next card; `ENTER`
plays the synth. In a synth, **hold `ESC` for a second** to put it back and return to the deck. `ESC` on the deck
closes FM-Zero.

In a synth:

| Keys | What they do |
| --- | --- |
| `A` `S` `D` `F` `G` `H` `J` `K` `L` | the white keys, C D E F G A B C D, as on a piano |
| `W` `E` `T` `Y` `U` `O` `P` | the black keys, above them: C# D# F# G# A# C# D# |
| `1` `2` · `3` `4` · `5` `6` · `7` `8` | the four knobs, down and up. Held, they keep turning, faster after a second; with `SHIFT`, five steps at a time |
| `9` `0` | the sounds (PRESETS), previous and next |
| `FN` + `1` `2` · `FN` + `3` `4` | SELECT and ALGORITHM, the FM-1's two big encoders: what they turn is on the key map |
| `Z` `X` `C` `V` `B` `N` `M` | the synth's pages (its EDIT, GLO, ENV, LFO, FX, SEQ, ARP buttons) |
| `CTRL` · `ALT` | an octave down, an octave up |
| `SPACE` · `BACKSPACE` · `ENTER` · `TAB` | the FM-1's PLAY, REC, SAVE and SEL: what each does in the synth is in the table below and on the key map |
| `ESC` | HOME; held a second, back to the deck |
| `FN` + `H` | the key map, on and off |
| `FN` + `S` · `FN` + `D` | volume down, up |

The number keys are the knobs of the page that is open, and the stub names them: on EFFIN's AMP page `1` `2` is
GAIN, on its STOMP page it is COMP. A synth remembers its sounds and settings (and FM-Zero the page you left it on),
so it opens the next time as you left it.

## The synths

Nineteen instruments, all made for [Emuwave](https://github.com/Santein/emuwave). Each is built here from its own
repository (`instruments/`, as submodules). The middle columns say what the FM-1's PLAY, REC and SEL do in each,
on `SPACE`, `BACKSPACE` and `TAB`.

| Synth | What it is | `SPACE` | `BACKSPACE` | `TAB` | One core |
| --- | --- | --- | --- | --- | --- |
| **[A DAMN FINE CUP OF SYNTHS](https://github.com/Santein/fm1-damnfine)** | An unofficial fan tribute to the mood of Twin Peaks: thirteen rooms, each its own instrument, a dream pad under every chord, a band | band | hold | the room's event | 16% |
| **[BOLLICINE](https://github.com/Santein/fm1-bollicine)** | A table of glasses: tap for the clink of a spoon, hold and the rim sings; a whisky tumbler whose ice cube slides back with a clack, champagne, bottles, a chandelier | beat | loop | pours water in: the pitch bends down | 8% |
| **[CARPENTERIAN](https://github.com/Santein/fm1-carpenterian)** | A night synthesizer in the manner of the one-man horror and action scores of the late seventies and eighties | drums | hold | | 12% |
| **[CONTINUE?](https://github.com/Santein/fm1-continue)** | A chiptune instrument: two pulses, a 4-bit bass and noise drums, played live or looped over two bars, in eight worlds, with a game if you want one | loop | record | upside down | 2% |
| **[COSMIQUE](https://github.com/Santein/fm1-cosmique)** | A space disco machine: a string machine and a sequenced bass sent into orbit | drums | hold | liftoff | 13% |
| **[EFFIN GUITARS](https://github.com/Santein/fm1-effin)** | An electric guitar: six plucked strings, real pickups, a pedalboard, a two-stage amp and a cab. Twelve styles, clean to heavy metal | boost | palm mute | tap tempo | 12% |
| **[GET IN THE ROBOT, SHINJI](https://github.com/Santein/fm1-getintherobot)** | A giant-robot synthesizer: one dial, SYNC, takes it from a lonely cello to brassy marching saws to a berserk roar | beat | hold | boarding | 11% |
| **[HARDER BETTER FARTER STRONGER](https://github.com/Santein/fm1-farter)** | A fart synthesizer: every fart played, none sampled. Cheeks, pressure, juice and a room, and a beat to fart along to | beat | | let one rip | 16% |
| **[HERO'S JOURNEY](https://github.com/Santein/fm1-herosjourney)** | Medieval music in twelve illuminated stages: lute, horn, harp, monks, hurdy-gurdy, bagpipes, bells, and a minstrel who improvises | the band | hold | drone | 4% |
| **[HOLLY JOLLY XMAS](https://github.com/Santein/fm1-hollyjolly)** | A machine to write Christmas songs on: an eight-voice orchestra, a bass line, a top voice, sleigh bells and snow | drums | hold | magic | 13% |
| **[IBISCUS](https://github.com/Santein/fm1-ibiscus)** | Chords with one finger, a voicing dial, strums, arpeggios and patterns, a bass that follows, beats and a looper ([its keys](#ibiscus-keys)) | maj7 | 9 | key mode | 7% |
| **[KILT](https://github.com/Santein/fm1-kilt)** | The Highland bagpipes: a bright, nasal chanter (or up to four pipers) over two tenor drones and a bass drone | drums | | | 15% |
| **[LA DISCO GIGIQUE](https://github.com/Santein/fm1-gigique)** | An Italodisco machine: a six-voice supersaw polysynth, an AUTO BASS that runs octaves under your chords, and the drums | drums | hold | | 14% |
| **[NASTRO](https://github.com/Santein/fm1-nastro)** | A tape-loop instrument: a 1970s reel-to-reel deck that records what you play into a loop of tape, and lets it wear | motor | record, overdub | half speed | 8% |
| **[ORGANS IMPLANT](https://github.com/Santein/fm1-organs)** | Ten organs, each transplanted into an organ of the body: a tonewheel in the heart, a cathedral in the lungs, a steam calliope in the stomach | rhythm box | hold | the speaker, slow or fast | 9% |
| **[PAZZIATE PAZZIÀ PAZZIATATÀ](https://github.com/Santein/fm1-pazziate)** | A Neapolitan street band: you play the tune on mandolin, voice or accordion, the band plays around you | the band | finale | pazziata: faster and faster | 11% |
| **[ROBOTIQUE](https://github.com/Santein/fm1-robotique)** | A French-touch robot synth: a six-voice Juno through one big filter, a talk box that sings U O A E I, and the pump | beat | hold | | 6% |
| **[TOKYO TWILIGHT](https://github.com/Santein/fm1-citypop)** | A Japanese City Pop machine: an eight-voice FM electric piano in the DX manner, with an analog layer for brass | drums | hold | tom fill | 10% |
| **[WALK OF LIFE](https://github.com/Santein/fm1-walkoflife)** | A generative garden: four walkers play loops that slowly change by themselves; you set the harmony (`CTRL` first, the keys under middle C) and steer | walk | freeze | leap | 10% |

*One core*: how much of one of the CardputerZero's four cores each synth takes to play a six-note chord over its
beat, measured on the device with FM-Zero 0.5.0. BOLLICINE, CONTINUE?, HERO'S JOURNEY, IBISCUS and WALK OF LIFE came in
0.6.0: theirs is the time the device takes to render the same thing without playing it.
Even the heaviest leaves the other three cores, and most of the first, free.

### IBISCUS' keys

IBISCUS turns the page keys into chord buttons: hold one or more, then press a note, which is the chord's root.

| Keys | What they do |
| --- | --- |
| `Z` `X` `C` `V` | DIM, MIN, MAJ, SUS |
| `B` `N` `SPACE` `BACKSPACE` | add the 6, the minor 7, the major 7, the 9 |
| `TAB` | KEY mode: every note plays the chord that belongs to the key |
| `M` | the next page of knobs (their names are on the synth's own screen) |
| `CTRL` | the loop: record, close it, overdub; held, undo |
| `ALT` | the beat; held, the chord buttons play drums |
| `ESC` | the loop plays or stops |

So `C` + `SPACE` + `BACKSPACE`, then `A`, is Cmaj9.

<p align="center">
  <img src="docs/media/synths.png" width="860" alt="The nineteen synths on FM-Zero, each with a chord held: their own screens on the left, their stubs on the right in their own colours">
</p>

More are coming: the synths of fm1-dock's catalog.
How to add one is [below](#adding-a-synth).

## Building it

```sh
git clone --recurse-submodules https://github.com/Santein/fm-zero
cd fm-zero
make            # the simulator: build/sim/fm-zero, to play on a computer (needs SDL3: brew install sdl3)
make check      # every synth played headless from tests/: a WAV and screenshots of each, in build/check
make cp0        # the CardputerZero's build, build/cp0 (needs Docker)
make deb        # and its package, dist/fm-zero_<version>_arm64.deb
```

`make cp0` builds in a `debian:trixie` arm64 container, the CardputerZero's own Debian, so what it builds links
against what is on the device. The simulator takes the same keys by position: Option is `ALT`, Cmd is `FN`, F1 to F4
are `FN` + `1` to `4`, and the key left of `1` is `FN` + `H`.

Without a screen or a sound card, `fm-zero --render <synth> <script> <out.wav> [dir]` plays a script as fast as it
renders: lines like `1500 down A`, `2000 tap SPACE`, `3000 shot chord` (see `tests/`). With `FMZERO_FILM=<dir>` it
also keeps every frame, 30 a second; `tools/film.py` makes the video at the top from them.

## How it works

| | |
| --- | --- |
| `src/host.c` | what fm1-dock's firmware gives a module (`hb_host_t`): its 240 x 240 screen, drawn with fm1-dock's own drawing code and font; its settings and banks, as files; the time; one lock, so the sound thread and the keys never meet inside it |
| `src/shell.c` | the card: FM-Zero's face for a synth, and its keys |
| `src/library.c` | the deck |
| `src/draw.c` | FM-Zero's own drawing: a 5 x 7 font, rules, perforations, and the synth's screen brought to 170 x 170 by averaging |
| `src/plat_cp0.c` | the CardputerZero: the screen (fbdev), the keyboard (evdev, shared with the launcher), the sound (ALSA, 256-frame periods, on a thread of its own) and the backlight, kept on |
| `src/plat_sdl.c` | the simulator, on SDL3 |
| `cards/<synth>.card` | what FM-Zero knows of a synth that its module does not say: its pages and knobs' names, its colour, what its buttons do (`tools/card.py` writes it from the synth's README) |
| `instruments/<synth>` | the synth's own repository, a submodule |
| `assets/` | the launcher's icon and entry, and `fm-zero-launch`, which the launcher runs |
| `app-builder.json`, `store/` | the CardputerZero Store's listing: its words, icon and screenshots (`tools/store.py` makes the pictures from `make check`'s) |

Each synth is built as a shared library (`mods/<synth>.so`) whose one export is its module, with the flags fm1-dock
builds it with where they matter (single-precision floats, no fused multiply-adds), and FM-Zero loads the one you
pick. Its `render()` runs in the sound thread and nothing else of it at the same time, as in the FM-1's audio
interrupt; its `draw()` runs beside it, as on the FM-1, and the screen is redrawn 60 times a second.

The keyboard's `FN` and `SYM` are layers the keyboard keeps to itself: no program ever sees them pressed. So `FN` +
a key reaches FM-Zero as what that layer makes of it: `FN` + `1` is F1, `FN` + `H` is HELP, `FN` + `S` is volume down.

## Adding a synth

1. `git submodule add <its repository> instruments/<id>`: an fm1-dock module, its `.c` files at the top
2. `python3 tools/card.py instruments/<id>` writes `cards/<id>.card` from its `instrument.json` and the pages table of
   its README; read it, and say in `tools/card.py`'s `EXTRA` what its buttons do
3. `make check`, and look at what it drew in `build/check/<id>/` (give it a script of its own, `tests/<id>.script`,
   if the default one does not show it well)

A card, line by line:

```
title = EFFIN GUITARS
by = Emuwave
kind = ELECTRIC GUITAR
accent = #ff5a28
blurb = An electric guitar: six plucked strings, ...
opens = 3                                             the page the synth opens on
page = EDIT GUITAR | PICKUP | PICK | SUSTAIN | MUTE   its button, the page's name, KNOB1 to KNOB4; on Z X C V B N M
spin = WAH | BEND | STYLE                             what SELECT, ALGORITHM and PRESETS turn
play = BOOST                                          and what PLAY, REC, SAVE and SEL do
oct = LOOP | BEAT                                     OCT- and OCT+, where they are not the octave (IBISCUS)
```

## Status

Played on a CardputerZero (Debian 13, kernel 6.18), from its launcher: screen, speaker and keyboard as `plat_cp0.c`
expects, with the fourteen synths of 0.5.0. 0.6.0, with their new versions and five more synths, has been played
headless and in the simulator, not on the device yet. Checked headless in macOS and in arm64 Linux, and in the simulator. EFFIN
GUITARS was compared with the FM-1's own firmware in Emuwave's emulator: the same partials, the same spectrum.

Not tried yet: a MIDI keyboard plugged into the CardputerZero (the synths understand MIDI; FM-Zero does not listen
for it yet). If you run FM-Zero, please say how it went in an issue.

## Credits and licences

FM-Zero is GPL-3.0-only ([LICENSE](LICENSE)), made by [Santein](https://github.com/Santein). It builds on
[fm1-dock](https://github.com/joakimeriksson/fm1-dock) (GPL-3.0-only, Joakim Eriksson and its contributors): its
module interface, `hb_module.h`, and its drawing and font (`gfx.c` by Leo Kuroshita, Hügelton Instruments; Terminus)
are what `host.c` gives a module. Each synth keeps its own licence and author, in its own repository under
`instruments/`. BOLLICINE's singing wine glasses and its tumbler with the ice cube were an idea by
[u/MixAnalytic](https://www.reddit.com/user/MixAnalytic/).

"M-VAVE" and "FM-1" are M-VAVE's names; "M5Stack" and "CardputerZero" are M5Stack's. FM-Zero is not affiliated with,
made or endorsed by either.
