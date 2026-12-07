#!/usr/bin/env bash
# Prints the README states as JSON (tests/readme_states.cpp), built against QtCore like run-unit.sh.
set -eu
cd "$(dirname "$0")/.."
if ! pkg-config --exists Qt6Core 2>/dev/null; then
    exec nix shell nixpkgs#qt6.qtbase nixpkgs#pkg-config nixpkgs#gcc --command "$0" "$@"
fi
out=${TMPDIR:-/tmp}/rln_readme_states
c++ -std=c++17 -Wall -Wextra -Werror -fPIC -Isrc -DFIXTURES="\"$PWD/tests/fixtures\"" \
    tests/readme_states.cpp src/RlnStatus.cpp $(pkg-config --cflags --libs Qt6Core) -o "$out"
"$out"
