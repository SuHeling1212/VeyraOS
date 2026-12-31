#!/bin/sh
set -eu
cd "$(dirname "$0")"
disk=${VEYRA_DISK:-build/objects.raw}
set --
if [ "${VEYRA_DISKLESS:-0}" != 1 ]; then
    if [ ! -e "$disk" ]; then (set -C; dd if=/dev/zero of="$disk" bs=524288 count=1 status=none); fi
    set -- -drive "if=none,file=$disk,format=raw,id=objects" -device virtio-blk-device,drive=objects
fi
exec qemu-system-aarch64 -machine virt,gic-version=3 -cpu cortex-a57 -m 320M -smp "${VEYRA_CPUS:-1}" -global virtio-mmio.force-legacy=false "$@" -nodefaults -display none -serial stdio -monitor none -no-reboot -kernel build/veyra.elf
