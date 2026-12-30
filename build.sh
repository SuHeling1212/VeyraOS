#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p build
set -- --target arm64-virt-runtime kernel/main.vir -o build/veyra.elf --mmu on --allow-hardware timer,uart0 --opt-level "${OPT:-2}"
if test -f tasks/client.vir; then set -- "$@" --task-a tasks/client.vir; fi
"${VIRELC:-../repo/virelc}" "$@"
