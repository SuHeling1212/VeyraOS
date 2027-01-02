#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
test "$#" = 1 || { echo "usage: $0 /path/to/bcm2711-rpi-4-b.dtb" >&2;exit 2; }
test -f build/raspi4/kernel8.img && test -f "$1"
exec qemu-system-aarch64 -machine raspi4b -m 2G -kernel build/raspi4/kernel8.img -dtb "$1" -display none -serial stdio -monitor none
