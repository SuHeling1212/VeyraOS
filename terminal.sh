#!/bin/sh
# Build and bind the terminal to its own disk, preserving the installation ID.
set -eu
cd "$(dirname "$0")"
mkdir -p build
export VEYRA_DISK=${VEYRA_DISK:-build/terminal.raw}
if [ ! -e "$VEYRA_DISK" ]; then
    "${VIRELC:-../repo/virelc}" --target arm64-el0 apps/terminal.vir -o build/terminal.bin
    python3 tools/install.py "$VEYRA_DISK" 0 build/terminal.bin
fi
VEYRA_INIT_SLOT=0 VEYRA_INIT_FOREGROUND=1 ./build.sh
if [ "${1:-}" = --test ]; then exec python3 tests/terminal.py; fi
exec ./run.sh
