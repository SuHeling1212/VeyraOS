#!/bin/sh
set -eu
cd "$(dirname "$0")"
disk=${VEYRA_DISK:-build/objects.raw}
set --
if [ "${VEYRA_DISKLESS:-0}" != 1 ]; then
    if [ ! -e "$disk" ]; then (set -C; dd if=/dev/zero of="$disk" bs=524288 count=1 status=none); fi
    set -- -drive "if=none,file=$disk,format=raw,id=objects" -device virtio-blk-device,drive=objects
fi
cpus=${VEYRA_CPUS:-1}
case "$cpus" in 1|2|3|4) ;; *) echo "expected 1..4 CPUs" >&2; exit 2;; esac
# QEMU's ELF boot does not pass the Linux boot protocol's FDT pointer.
# Export the hardware description for this machine, then load it read-only.
dtb=${VEYRA_DTB:-build/virt-$cpus.dtb}
if [ -z "${VEYRA_DTB:-}" ]; then
    tmp=$(mktemp build/dtb.XXXXXX)
    trap 'rm -f "$tmp"' EXIT
    qemu-system-aarch64 -machine "virt,gic-version=3,dumpdtb=$tmp" -cpu cortex-a57 -m 320M -smp "$cpus" -global virtio-mmio.force-legacy=false "$@" -nodefaults -display none -serial null -monitor none
    mv "$tmp" "$dtb"
    trap - EXIT
fi
test -s "$dtb" && test "$(wc -c <"$dtb")" -le 1048576 || exit 2
exec qemu-system-aarch64 -machine virt,gic-version=3 -cpu cortex-a57 -m 320M -smp "$cpus" -global virtio-mmio.force-legacy=false "$@" -nodefaults -display none -serial stdio -monitor none -device "loader,file=$dtb,addr=0x45200000,force-raw=on" -kernel build/veyra.elf
