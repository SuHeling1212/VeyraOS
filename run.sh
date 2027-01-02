#!/bin/sh
set -eu
cd "$(dirname "$0")"
if [ -e build/test-fixture ] && [ "$(cat build/test-fixture)" = 1 ] && [ "${VEYRA_TEST_FIXTURE:-0}" != 1 ]; then
    echo "Refusing to boot an integration-test image without explicit test mode" >&2
    exit 2
fi
if [ -e build/test-selfboot ] && [ "$(cat build/test-selfboot)" = 1 ] && [ "${VEYRA_TEST_BOOT:-0}" != 1 ] && [ "${VEYRA_TEST_FIXTURE:-0}" != 1 ]; then
    echo "Refusing to boot a self-test image without explicit test mode" >&2
    exit 2
fi
ram=$(cat build/ram-mib)
disk=${VEYRA_DISK:-build/objects.raw}
set --
if [ "${VEYRA_DISKLESS:-0}" != 1 ]; then
    if [ ! -e "$disk" ]; then (set -C; dd if=/dev/zero of="$disk" bs=524288 count=1 status=none); fi
    set -- -drive "if=none,file=$disk,format=raw,id=objects" -device virtio-blk-device,drive=objects
fi
if [ "${VEYRA_DEVICES:-0}" = 1 ]; then
    gpu=virtio-gpu-device
    if [ "${VEYRA_VENUS:-0}" = 1 ]; then
        if qemu-system-aarch64 -device virtio-gpu-gl-pci,help 2>&1 | grep -q 'venus='; then
            gpu=virtio-gpu-gl-pci,blob=true,venus=true,hostmem=128M
        else
            echo "Venus unavailable on this QEMU; using CPU scanout" >&2
            VEYRA_VENUS=0
        fi
    fi
    set -- "$@" -device virtio-keyboard-device -device virtio-mouse-device -device "$gpu"
fi
machine=virt,gic-version=3
if [ "${VEYRA_VENUS:-0}" = 1 ]; then machine="$machine,highmem-ecam=off,highmem-mmio=off"; fi
cpus=${VEYRA_CPUS:-1}
case "$cpus" in 1|2|3|4) ;; *) echo "expected 1..4 CPUs" >&2; exit 2;; esac
# QEMU 10.0.x MTTCG may stall host-visible blob UNMAP with sleeping
# secondary vCPUs. Keep guest SMP, but use serialized TCG for this software
# Vulkan profile. This is a host compatibility setting, not a speed claim.
if [ "${VEYRA_VENUS:-0}" = 1 ] && [ "$cpus" -gt 1 ]; then
    set -- "$@" -accel tcg,thread=single
fi
# QEMU's ELF boot does not pass the Linux boot protocol's FDT pointer.
# Export the hardware description for this machine, then load it read-only.
dtb=${VEYRA_DTB:-build/virt-$cpus-${VEYRA_DEVICES:-0}.dtb}
if [ -z "${VEYRA_DTB:-}" ]; then
    tmp=$(mktemp build/dtb.XXXXXX)
    trap 'rm -f "$tmp"' EXIT
    qemu-system-aarch64 -machine "$machine,dumpdtb=$tmp" -cpu cortex-a57 -m "${ram}M" -smp "$cpus" -global virtio-mmio.force-legacy=false "$@" -nodefaults -display "${VEYRA_DISPLAY:-none}" -serial null -monitor none
    mv "$tmp" "$dtb"
    trap - EXIT
fi
test -s "$dtb" && test "$(wc -c <"$dtb")" -le 1048576 || exit 2
if [ -n "${VEYRA_NET_FD:-}" ]; then
    case "$VEYRA_NET_FD" in *[!0-9]*) exit 2;; esac
    set -- "$@" -netdev "socket,id=wire,fd=$VEYRA_NET_FD" -device virtio-net-device,netdev=wire,mac=52:54:00:56:45:59
fi
if [ -n "${VEYRA_QMP:-}" ]; then
    set -- "$@" -qmp "unix:$VEYRA_QMP,server=on,wait=off"
fi
if [ "$(cat build/vkm-enabled 2>/dev/null || true)" = 1 ]; then
    image=${VEYRA_TRUSTED_INPUT:-build/input.vkm}
    test -s "$image" && test "$(wc -c <"$image")" -le 4208 || exit 2
    size=$(wc -c <"$image")
    set -- "$@" -device "loader,addr=0x4560fff8,data=$size,data-len=8" -device "loader,file=$image,addr=0x45610000,force-raw=on"
fi
serial=stdio
if [ -n "${VEYRA_SERIAL_LOG:-}" ]; then
    serial="file:$VEYRA_SERIAL_LOG"
    set -- "$@" -qmp stdio
fi
exec qemu-system-aarch64 -machine "$machine" -cpu cortex-a57 -m "${ram}M" -smp "$cpus" -global virtio-mmio.force-legacy=false "$@" -nodefaults -display "${VEYRA_DISPLAY:-none}" -serial "$serial" -monitor none -device "loader,file=$dtb,addr=0x45200000,force-raw=on" -kernel build/veyra.elf
