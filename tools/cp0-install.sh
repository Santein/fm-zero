#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Put the CardputerZero's build on a CardputerZero over SSH, without a package: the program, its synths and cards in
# ~/.local/opt/zerowave (no root needed: an update is this script again). The launcher's entry needs root once: the
# script prints the one sudo command to run on the device, if the entry is not there yet.
#   tools/cp0-install.sh [ssh host]      (default: cardputer, as in ~/.ssh/config)
set -e
HOST="${1:-cardputer}"
[ -x build/cp0/zerowave ] || make cp0
ssh "$HOST" 'mkdir -p ~/.local/opt/zerowave'
COPYFILE_DISABLE=1 tar --no-xattrs -C build/cp0 -cf - zerowave mods cards | ssh "$HOST" 'tar -C ~/.local/opt/zerowave -xf -'
scp -q assets/zerowave.png assets/zerowave-launch assets/zerowave.desktop "$HOST":.local/opt/zerowave/
if ssh "$HOST" 'test -e /usr/share/APPLaunch/applications/zerowave.desktop'; then
  echo "-> $HOST: updated (open Zerowave from the launcher)"
else
  echo "-> $HOST: copied. Once, on the CardputerZero (or over ssh -t $HOST), put Zerowave in the launcher:"
  echo "   sudo sh ~/.local/opt/zerowave/zerowave-launch --install"
fi
