#!/usr/bin/env bash
# Unit tests for the parsers (src/RlnStatus.*, src/NodeStatus.*), against QtCore only. Builds into $TMPDIR.
# Then the view's stage track derivation (src/qml/Stages.js) with node, when node is on PATH.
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
if command -v node >/dev/null 2>&1; then
    node tests/stages_test.mjs
else
    echo "stages: skipped (no node on PATH)"
fi
