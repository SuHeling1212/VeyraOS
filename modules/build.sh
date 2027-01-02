#!/bin/sh
set -eu
mkdir -p build
for name in queue input; do
    aarch64-linux-gnu-gcc -O2 -ffreestanding -mgeneral-regs-only -fno-stack-protector -fno-pic -fno-asynchronous-unwind-tables -fno-unwind-tables -c modules/"$name".c -o build/"$name".o
    aarch64-linux-gnu-ld -Ttext=0 -e vkm_init build/"$name".o -o build/"$name".elf
    aarch64-linux-gnu-objcopy -j .text -O binary build/"$name".elf build/"$name".bin
    python3 modules/install.py build/"$name".elf build/"$name".bin build/"$name".vkm
done
