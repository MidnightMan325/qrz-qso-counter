#!/usr/bin/env bash
# Build QRZ QSO Counter and install it for the current user (~/.local).
# Run it again after "git pull" to update.
#
#   ./install.sh               install to ~/.local (no sudo needed)
#   PREFIX=/usr/local ./install.sh   install system-wide (run with sudo)
set -euo pipefail

cd "$(dirname "$0")"
PREFIX="${PREFIX:-$HOME/.local}"

for cmd in cmake g++; do
  if ! command -v "$cmd" >/dev/null 2>&1; then
    echo "Missing '$cmd'. Install the build tools first:"
    echo "  sudo apt install build-essential cmake qtbase5-dev"
    exit 1
  fi
done

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PREFIX"
cmake --build build -j"$(getconf _NPROCESSORS_ONLN)"
cmake --install build

# Refresh the app menu and icon caches (harmless if the tools are missing)
update-desktop-database "$PREFIX/share/applications" >/dev/null 2>&1 || true
gtk-update-icon-cache -f -t "$PREFIX/share/icons/hicolor" >/dev/null 2>&1 || true

echo
echo "Installed to $PREFIX/bin/qrz-qso-counter"
echo "Start it from the app menu (\"QRZ QSO Counter\") or by typing: qrz-qso-counter"
