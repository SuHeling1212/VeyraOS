#!/bin/sh
set -eu
cd "$(dirname "$0")"
exec qemu-system-aarch64 -machine virt,gic-version=3 -cpu cortex-a57 -m 128M -smp 1 -nodefaults -display none -serial stdio -monitor none -no-reboot -kernel build/veyra.elf
