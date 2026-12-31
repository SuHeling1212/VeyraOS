#!/bin/sh
set -eu
cd "$(dirname "$0")"
disk=${VEYRA_DISK:-build/objects.raw}
if [ ! -e "$disk" ]; then (set -C; dd if=/dev/zero of="$disk" bs=524288 count=1 status=none); fi
exec qemu-system-aarch64 -machine virt,gic-version=3 -cpu cortex-a57 -m 320M -smp 1 -global virtio-mmio.force-legacy=false -drive "if=none,file=$disk,format=raw,id=objects" -device virtio-blk-device,drive=objects -nodefaults -display none -serial stdio -monitor none -no-reboot -kernel build/veyra.elf
