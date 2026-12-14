#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A synth whose repository is not out yet, built from a checkout of it: its sources, instrument.json, README and screen
# copied into local/<id>/ with its card (not in git; a copy, not a link, so the Docker build sees it too). Once its repository is out,
# delete local/<id> and: git submodule add https://github.com/Santein/fm1-<id> instruments/<id>
#   tools/local.sh ~/src/emuwave/instruments/<id> [...]
set -e
for SRC in "$@"; do
  ID="$(basename "$SRC")"
  mkdir -p "local/$ID"
  cp "$SRC"/*.c "$SRC"/instrument.json "local/$ID/"
  for f in "$SRC"/*.h "$SRC"/README.md "$SRC/screen_$ID.png"; do
    if [ -e "$f" ]; then cp "$f" "local/$ID/"; fi
  done
  python3 "$(dirname "$0")/card.py" "local/$ID" "local/$ID/$ID.card" >/dev/null
  echo "-> local/$ID (and its card, local/$ID/$ID.card)"
done
