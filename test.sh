#!/bin/sh
set -eu
cd "$(dirname "$0")"
python3 -B -m unittest discover
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror tests/wide.cpp -o "$work/wide"
"$work/wide"
echo "Checked viewport selection, HUD anchors and resolution fallback"
