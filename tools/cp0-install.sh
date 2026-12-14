#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Put the CardputerZero's build on a CardputerZero over SSH, without a package: the program, its synths and cards in
# ~/.local/opt/fm-zero (no root needed: an update is this script again). The launcher's entry needs root once: the
# script prints the one sudo command to run on the device, if the entry is not there yet.
#   tools/cp0-install.sh [ssh host]      (default: cardputer, as in ~/.ssh/config)
set -e
HOST="${1:-cardputer}"
[ -x build/cp0/fm-zero ] || make cp0
ssh "$HOST" 'mkdir -p ~/.local/opt/fm-zero'
COPYFILE_DISABLE=1 tar --no-xattrs -C build/cp0 -cf - fm-zero mods cards | ssh "$HOST" 'tar -C ~/.local/opt/fm-zero -xf -'
scp -q assets/fm-zero.png assets/fm-zero-launch assets/fm-zero.desktop "$HOST":.local/opt/fm-zero/
if ssh "$HOST" 'test -e /usr/share/APPLaunch/applications/fm-zero.desktop'; then
  echo "-> $HOST: updated (open FM-Zero from the launcher)"
else
  echo "-> $HOST: copied. Once, on the CardputerZero (or over ssh -t $HOST), put FM-Zero in the launcher:"
  echo "   sudo sh ~/.local/opt/fm-zero/fm-zero-launch --install"
fi
