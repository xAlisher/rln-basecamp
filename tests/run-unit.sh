#!/usr/bin/env bash
# Unit tests for the row parser (src/RlnStatus.*) and gift links (src/GiftLink.*), against QtCore
# only. Builds into $TMPDIR. Needs a Qt 6 with pkg-config files; without one on PATH it runs itself
# in a nix shell.
set -eu
cd "$(dirname "$0")/.."
if ! pkg-config --exists Qt6Core 2>/dev/null; then
    exec nix shell nixpkgs#qt6.qtbase nixpkgs#pkg-config nixpkgs#gcc --command "$0" "$@"
fi
out=${TMPDIR:-/tmp}
c++ -std=c++17 -Wall -Wextra -Werror -fPIC -Isrc -DFIXTURES="\"$PWD/tests/fixtures\"" \
    tests/rln_status_test.cpp src/RlnStatus.cpp $(pkg-config --cflags --libs Qt6Core) -o "$out/rln_status_test"
c++ -std=c++17 -Wall -Wextra -Werror -fPIC -Isrc \
    tests/gift_link_test.cpp src/GiftLink.cpp $(pkg-config --cflags --libs Qt6Core) -o "$out/gift_link_test"
"$out/rln_status_test"
"$out/gift_link_test"
