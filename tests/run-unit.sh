#!/usr/bin/env bash
# Unit tests for the parsers (src/RlnStatus.*, src/NodeStatus.*), against QtCore only. Builds into $TMPDIR.
# Needs a Qt 6 with pkg-config files; without one on PATH it runs itself in a nix shell.
set -eu
cd "$(dirname "$0")/.."
if ! pkg-config --exists Qt6Core 2>/dev/null; then
    exec nix shell nixpkgs#qt6.qtbase nixpkgs#pkg-config nixpkgs#gcc --command "$0" "$@"
fi
flags="-std=c++17 -Wall -Wextra -Werror -fPIC -Isrc"
out=${TMPDIR:-/tmp}/rln_status_test
c++ $flags -DFIXTURES="\"$PWD/tests/fixtures\"" \
    tests/rln_status_test.cpp src/RlnStatus.cpp $(pkg-config --cflags --libs Qt6Core) -o "$out"
"$out"
out=${TMPDIR:-/tmp}/node_status_test
c++ $flags -DFIXTURES="\"$PWD/tests/fixtures\"" \
    tests/node_status_test.cpp src/NodeStatus.cpp $(pkg-config --cflags --libs Qt6Core) -o "$out"
"$out"
