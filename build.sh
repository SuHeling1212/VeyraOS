#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p build
"${VIRELC:-../repo/virelc}" --target arm64-el0 tasks/client.vir -o build/probe.bin
aarch64-linux-gnu-gcc -c arch/arm64/enter.S -o build/enter.o
aarch64-linux-gnu-gcc -c -O2 -ffreestanding -mgeneral-regs-only -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-stack-protector drivers/block.c -o build/block.o
entry=kernel/main.vir
if test "${VEYRA_TEST_GC:-0}" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed "/io.println(\"K15 recovery\")/r tests/gc.vir" kernel/main.vir >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_GRAPH:-0}" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed "/io.println(\"K15 recovery\")/r tests/graph.vir" kernel/main.vir >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_ARENA:-0}" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed -e "/io.println(\"K2 page isolation\")/r tests/arena.vir" -e "/io.println(\"K3 object registry\")/r tests/registry.vir" kernel/main.vir >build/check/main.vir
    entry=build/check/main.vir
fi
if test "${VEYRA_TEST_SMP:-0}" = 1; then
    mkdir -p build/check
    cp kernel/*.vir build/check/
    sed '/io.println("K2 page isolation")/r tests/cores.vir' kernel/main.vir >build/check/main.vir
    entry=build/check/main.vir
fi
set -- --target arm64-virt-runtime "$entry" -o build/veyra.elf --native-object build/block.o --native-object build/enter.o --mmu on --allow-hardware timer,uart0 --opt-level "${OPT:-2}"
"${VIRELC:-../repo/virelc}" "$@"
