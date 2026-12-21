#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A synth's card (cards/<id>.card) from its own repository: the title, author, colour and words from its
instrument.json, the pages from its README's table (| Button | Page | KNOB1 | KNOB2 | KNOB3 | KNOB4 |), and what
SELECT, ALGORITHM, PRESETS, PLAY, REC, SAVE and SEL do in it from EXTRA below (read off each README by hand).
   tools/card.py instruments/kilt [cards/kilt.card]      (the card's path by default: cards/<id>.card)"""
import json
import re
import sys
import unicodedata
from pathlib import Path

# what the README's prose says the spinning controls and the four buttons do; pages for synths with no table
EXTRA = {
    "carpenterian": {"kind": "NIGHT SYNTHESIZER", "spin": "PATTERN | CUTOFF | SOUND", "play": "DRUMS", "rec": "HOLD"},
    "citypop": {"short": "TWILIGHT", "kind": "CITY POP MACHINE", "spin": "BASS LINE | INDEX | SOUND", "play": "DRUMS", "rec": "HOLD", "sel": "TOM FILL"},
    "cosmique": {"spin": "BASS LINE | CUTOFF | SOUND", "play": "DRUMS", "rec": "HOLD", "sel": "LIFTOFF"},
    "effin": {"opens": 3, "blurb": "An electric guitar: six plucked strings, real pickups, a pedalboard, a two-stage amp and a cab. Twelve styles, clean to heavy metal.", "spin": "WAH | BEND | STYLE", "play": "BOOST", "rec": "MUTE", "sel": "TAP"},
    "farter": {"short": "FARTER", "blurb": "A fart synthesizer: every fart played, none sampled. Cheeks, pressure, juice and a room, and a beat to fart along to.", "spin": "SPEED | TONE | FART", "play": "BEAT", "sel": "LET RIP"},
    "gigique": {"opens": 4, "short": "GIGIQUE", "blurb": "An Italodisco machine: a six-voice supersaw polysynth, an AUTO BASS that runs octaves under your chords, and the drums.", "spin": "BASS LINE | CUTOFF | SOUND", "play": "DRUMS", "rec": "HOLD"},
    "hollyjolly": {"short": "HOLLY JOLLY", "kind": "CHRISTMAS SONG MACHINE", "blurb": "A machine to write Christmas songs on: an eight-voice orchestra, a bass line, a top voice, sleigh bells and snow.", "spin": "BASS LINE | CUTOFF | SOUND", "play": "DRUMS", "rec": "HOLD", "sel": "MAGIC"},
    "kilt": {"spin": "GUST | WIND | TARTAN", "play": "DRUMS"},
    "nastro": {"opens": 2, "blurb": "A tape-loop instrument: a 1970s reel-to-reel deck that records what you play into a loop of tape, and lets it wear.", "spin": "SPEED | WEAR | PRESET", "play": "MOTOR", "rec": "REC / DUB", "sel": "HALF SPEED",
               "pages": ["EDIT SOURCE | SOURCE | TONE | ATTACK | RELEASE",
                         "GLO TAPE | WEAR | WOW | FLUTTER | HISS",
                         "ENV DECK | SPEED | REC LVL | MIX | SATUR",
                         "FX SPACE | ECHO | TIME | FEEDBK | AGE",
                         "SEQ BACKWARDS",
                         "ARP FREEZE",
                         "LFO ERASE (TWICE)"]},
    "robotique": {"opens": 2, "kind": "FRENCH-TOUCH ROBOT", "blurb": "A French-touch robot synth: a six-voice Juno through one big filter, a talk box that sings U O A E I, and the pump.", "spin": "MOUTH | CUTOFF | SOUND", "play": "BEAT", "rec": "HOLD"},
    "damnfine": {"short": "DAMN FINE", "kind": "A SMALL-TOWN DREAM", "spin": "BASS LINE | TONE | ROOM", "play": "BAND", "rec": "HOLD", "sel": "EVENT"},
    "getintherobot": {"short": "ROBOT", "kind": "GIANT-ROBOT SYNTHESIZER", "spin": "SYNC | TONE | SOUND", "play": "BEAT", "rec": "HOLD", "sel": "BOARD"},
    "organs": {"kind": "ORGAN TRANSPLANT", "blurb": "Ten organs, each transplanted into an organ of the body: a tonewheel in the heart, a cathedral in the lungs, a steam calliope in the stomach.", "spin": "TRANSPLANT | SWELL | ORGAN", "play": "RHYTHM", "rec": "HOLD", "sel": "ROTOR",
               "pages": ["EDIT STOPS LOW | 16' | 8' | 5 1/3' | 4'",
                         "GLO STOPS HIGH | 2 2/3' | 2' | 1 3/5' | 1'",
                         "ENV VOICE | ATTACK | RELEASE | CHIFF | PERC",
                         "LFO MOTION | VIBRATO | RATE | ROTOR | ENSEMBLE",
                         "FX ROOM | REVERB | SIZE | DRIVE | TONE",
                         "SEQ RHYTHM | RHYTHM | TEMPO | DRUMS | WIND",
                         "ARP NEXT RHYTHM | RHYTHM | TEMPO | DRUMS | WIND"]},
    "pazziate": {"short": "PAZZIATE", "kind": "STREET BAND", "blurb": "A Neapolitan street band on your keys: you play the tune on mandolin, voice or accordion, the band plays around you.", "spin": "STYLE | TEMPO | SCENE", "play": "THE BAND", "rec": "FINALE", "sel": "PAZZIATA",
                 "pages": ["EDIT THE VOICE | CHITARRA | SECONDA | TAMMORRA | PAZZIA",
                           "SEQ STYLE | CHITARRA | SECONDA | TAMMORRA | PAZZIA",
                           "LFO MINOR/MAJOR | CHITARRA | SECONDA | TAMMORRA | PAZZIA",
                           "FX THE PLACE | CHITARRA | SECONDA | TAMMORRA | PAZZIA",
                           "ARP GIRO/A MANO | CHITARRA | SECONDA | TAMMORRA | PAZZIA",
                           "ENV HOLD | CHITARRA | SECONDA | TAMMORRA | PAZZIA"]},
}


# local/extra.json (not in git): the same for the synths in local/, whose repositories are not out yet
_LOCAL = Path(__file__).resolve().parent.parent / "local/extra.json"
if _LOCAL.exists():
    EXTRA.update(json.loads(_LOCAL.read_text()))


def ascii_only(s):
    """FM-Zero's font is ASCII: PAZZIA's accent goes, the letter stays"""
    return unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode()


def first_sentence(s, limit=140):
    """the description's first sentence, cut at a comma or a colon if it is too long for the deck"""
    s = s.split(". ")[0].rstrip(".")
    while len(s) > limit:
        cut = max(s.rfind(", ", 0, limit), s.rfind(": ", 0, limit), s.rfind(" (", 0, limit))
        s = s[:cut] if cut > 40 else s[:limit].rsplit(" ", 1)[0]
    return s + "."


def main():
    src = Path(sys.argv[1])
    sid = src.name
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else Path("cards") / f"{sid}.card"
    j = json.loads((src / "instrument.json").read_text())
    readme = (src / "README.md").read_text() if (src / "README.md").exists() else ""
    ex = EXTRA.get(sid, {})
    desc = j.get("description", "")
    head = re.split(r"[:,]", desc)[0]           # "An electric guitar: ..." / "A fart synthesizer, every ..."
    kind = head if len(re.sub(r"^(An?|The) ", "", head)) <= 23 else j.get("kind", "")
    kind = ex.get("kind") or re.sub(r"^(An?|The) ", "", kind).upper()
    pages = ex.get("pages")
    if pages is None:
        pages = []
        for m in re.finditer(r"^\| *([A-Z]+) *\| *([^|]+?) *\|([^\n]+)\|\s*$", readme, re.M):
            btn, page, knobs = m.group(1), m.group(2), [k.strip() for k in m.group(3).split("|")]
            if btn in ("Button",) or len(knobs) != 4:
                continue
            knobs = [re.sub(r"\s*\(.*?\)\s*", "", k).strip() for k in knobs]
            pages.append(f"{btn} {page.upper()} | " + " | ".join(k.upper() for k in knobs))
    lines = [f"# {j['title'].upper()} (instruments/{sid}): made by tools/card.py from its instrument.json and README",
             f"title = {ascii_only(j['title'].upper())}",
             *([f"short = {ex['short']}"] if ex.get("short") else []),
             f"by = {j.get('by', '')}",
             f"kind = {kind[:23]}",
             f"accent = {j.get('accent', '#f0c878')}",
             f"blurb = {ex.get('blurb') or first_sentence(desc)}"]
    lines += [f"page = {p}" for p in pages[:7]]
    for k in ("opens", "spin", "play", "rec", "save", "sel"):
        if ex.get(k):
            lines.append(f"{k} = {ex[k]}")
    out.write_text("\n".join(lines) + "\n")
    print(f"{out}: {len(pages)} pages")


if __name__ == "__main__":
    main()
