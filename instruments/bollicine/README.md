# BOLLICINE

A table of glasses for the FM-1 (an fm1-dock module), made for Emuwave. Tap a key for the clink of a spoon. Hold it and
the rim starts singing. Bend the pitch down and the glasses fill with water. And there is a heavy whisky tumbler with one
ice cube: let the bend go and the cube slides back with a clack.

The idea came in two comments from someone who had seen IBISCUS' flower open and wanted a row of wine glasses, then the
tumbler, and a whole beat played on the ice alone.

## The six glasses

Each one has its own model of the sound and its own picture. The keys are where the notes are, the water stands where
the bend has it, and the cube you see is the one that clacks.

| Glass | Tap | Hold | Sounds |
| --- | --- | --- | --- |
| **Wine glasses**, laid out as the keys are | a spoon on the rim | a wet finger round the rim | 1 WINE GLASSES, 2 LAST TOAST |
| **A whisky tumbler**, one ice cube | a thick, short clunk and the ice | the cube goes round | 3 ON THE ROCKS, 4 ICE ALONE |
| **Twelve champagne flutes** | thin and high | fizz | 5 CHAMPAGNE, 6 MIDNIGHT (an arpeggio) |
| **Franklin's armonica**, bowls on a spindle | hardly a touch | glass that sings, slow and close to a choir | 7 FRANKLIN, 8 GHOSTS |
| **Bottles** | a knock on the glass | breath across the neck | 9 BLOWN BOTTLE, 10 BOTTLE BAND |
| **A chandelier** | a shower of crystals | they go on tinkling | 11 CHANDELIER, 12 BALLROOM |

## Playing it

| Control | What it does |
| --- | --- |
| keys | tap: the clink; held: the rim |
| SCL, held | bends the pitch down and pours the water in; let go, it comes back (the pitch wheel does the same, both ways) |
| PRESETS | the sound: twelve, then USER 1-8 |
| ALGORITHM | RUB: how much a held key sings |
| SELECT | WATER poured in to stay: a semitone lower a click, up to twelve |
| PLAY | the beat and the loop, on and off |
| REC | a loop: the first note starts it, REC again closes it on the bar and goes on overdubbing, once more it just plays; held: emptied |
| OCT- OCT+ | the octave |
| SAVE | keeps the sound in a USER slot |

The knobs have eight pages:

| Button | Page | KNOB1 | KNOB2 | KNOB3 | KNOB4 |
| --- | --- | --- | --- | --- | --- |
| HOME | GLASS | HIT (felt to steel) | RUB | RING | TONE |
| EDIT | RIM | SWELL | AFTER (how long before it sings) | RELEASE | FINGER (its beating) |
| LFO | WATER | BEND (semitones) | POUR (how slowly) | SLOSH | DRIPS |
| ENV | ICE | ICE | SIZE | SWIRL | CLACK |
| FX | ROOM | ROOM | SIZE | ECHO | CHORUS |
| SEQ | BEAT | BEAT | TEMPO | VOLUME | SWING |
| ARP | ARP | ARP | RATE | OCTAVES | GATE |
| GLO, or HOME twice | TOUCH | TUNE | QUANT (the loop's) | VELO | LEVEL |

ICE works on every glass, not only the tumbler. ARP's last mode, TOAST, clinks every held glass at once.

**A beat on the ice alone**: pick 4 ICE ALONE, press REC and play. Every octave of the keys is the same kit: C the glass
put down on the table, C# a spoon, D and D# crushed ice, E and F# a tick, F the cube sliding, G A and B three clacks (low,
middle, high), G# a small cube, A# a handful of ice.

MIDI in: notes, channel 10 the drums, the pitch wheel, CC 1 the rub, CC 7, CC 64, program change, start, stop and clock.
MIDI out: what you play on channel 1, the drums on channel 4.

On the chip: 48% of the FM-1's CPU at worst (CHANDELIER, eight notes and the beat), 17 to 44% for the other eleven,
measured in fm1-emu's realistic mode (`FM1_STRICT=1`).

## Install it on an FM-1

BOLLICINE is an [fm1-dock](https://github.com/joakimeriksson/fm1-dock) module: fm1-dock 1.1 or later has to be on the
FM-1 first ([install it from its page](https://joakimeriksson.github.io/fm1-dock/#install), Chrome or Edge).

1. On [fm1-dock's page](https://joakimeriksson.github.io/fm1-dock/#console), connect the FM-1 over USB and drop
   `bollicine.dock` on the console's **Deploy a module**. Or from an fm1-dock checkout: `python3 tools/dock.py deploy bollicine.dock`.
2. Hold HOME on the FM-1 and pick BOLLICINE.

So far it has been played in the emulator only (fm1-emu, the FM-1's own firmware on an emulated chip), not yet on a
real FM-1.

## Build

With JieLi's toolchain (fm1-dock's `tools/get_toolchain.sh`; Docker on a Mac) and a checkout of fm1-dock:

```bash
./build.sh ~/src/fm1-dock      # -> bollicine.dock
```

`bollicine.c` is the sound, `sounds.h` the glasses, the sounds and the beats, `screen.h` the pictures (all drawn in code),
`panel.h` the controls.

## Licence

GPL-3.0-only ([LICENSE](LICENSE)). Made by [Santein](https://github.com/Santein) for Emuwave, on Joakim Eriksson's
fm1-dock.
