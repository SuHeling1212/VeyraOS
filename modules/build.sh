#!/bin/sh
set -eu
mkdir -p build
if [ "$#" = 0 ]; then set -- queue input; fi
for name do
    case "$name" in ""|*[!a-zA-Z0-9_]*) exit 2;; esac
    aarch64-linux-gnu-gcc -O2 -ffreestanding -mgeneral-regs-only -fno-stack-protector -fno-pic -fno-asynchronous-unwind-tables -fno-unwind-tables -c modules/"$name".c -o build/"$name".o
    aarch64-linux-gnu-ld -Ttext=0 -e vkm_init build/"$name".o -o build/"$name".elf
    python3 modules/install.py build/"$name".elf modules/"$name".json build/"$name".vkm
done
