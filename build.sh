#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p build
aarch64-linux-gnu-gcc -c -O2 -ffreestanding -mgeneral-regs-only -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-stack-protector drivers/block.c -o build/block.o
set -- --target arm64-virt-runtime kernel/main.vir -o build/veyra.elf --native-object build/block.o --mmu on --allow-hardware timer,uart0 --opt-level "${OPT:-2}"
if test -f tasks/client.vir; then set -- "$@" --task-a tasks/client.vir; fi
"${VIRELC:-../repo/virelc}" "$@"
