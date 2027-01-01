#!/bin/sh
# Use a separate object disk. Reinstalling creates a new application identity.
set -eu
cd "$(dirname "$0")"
export VEYRA_DISK=${VEYRA_DISK:-build/workbench.raw}
if [ "${VEYRA_DISKLESS:-0}" = 1 ]; then echo 'Workbench needs an object disk' >&2; exit 2; fi
case ${1:-} in
    ""|--foreground) ;;
    --dev)
        mkdir -p build
        scratch=$(mktemp -d build/dev.XXXXXX)
        VEYRA_DISK=$scratch/objects.raw
        echo "Fresh development disk: $VEYRA_DISK"
        ;;
    *) echo "Usage: $0 [--dev|--foreground]" >&2; exit 2 ;;
esac
mkdir -p build
if [ ! -e "$VEYRA_DISK" ]; then
    "${VIRELC:-../repo/virelc}" --target arm64-el0 apps/workbench.vir -o build/workbench.bin
    python3 tools/install.py "$VEYRA_DISK" 0 build/workbench.bin
else
    echo "Reusing $VEYRA_DISK and its installed slot 0 without reinstalling."
fi
if [ "${1:-}" = --foreground ]; then
    VEYRA_INIT_SLOT=0 VEYRA_INIT_FOREGROUND=1 ./build.sh
else
    ./build.sh
    echo 'After boot press Ctrl+] then f0. Type new Notes and press Enter.'
fi
exec ./run.sh
