#!/bin/sh
# fetch3d updater: rebuild from source and reinstall system-wide.
# usage: ./update.sh
set -e
cd "$(dirname "$0")"

echo "==> building fetch3d..."
make clean
make

echo "==> installing to /usr/local/bin (sudo password may be asked)..."
sudo make install

echo "==> installed: $(command -v fetch3d)"
echo "==> preview:"
exec fetch3d --frames 90
