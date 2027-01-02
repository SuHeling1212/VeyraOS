#!/bin/sh
set -eu
mkdir -p build
aarch64-linux-gnu-gcc -O2 -ffreestanding -mgeneral-regs-only -fno-stack-protector -fno-pic -fno-asynchronous-unwind-tables -fno-unwind-tables -c modules/input.c -o build/input.o
aarch64-linux-gnu-ld -Ttext=0 -e vkm_init build/input.o -o build/input.elf
aarch64-linux-gnu-objcopy -j .text -O binary build/input.elf build/input.bin
python3 modules/install.py build/input.elf build/input.bin build/input.vkm
