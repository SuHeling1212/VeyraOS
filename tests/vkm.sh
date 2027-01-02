#!/bin/sh
set -eu
unset VEYRA_VKM_IMAGES VEYRA_TRUSTED_INPUT VEYRA_TRUSTED_QUEUE
export VEYRA_VKM_TEST=1
export VEYRA_VKM=1 VEYRA_DEVICES=1 VEYRA_DISKLESS=1
sh tests/vkm-host.sh
keys=$(mktemp -d)
trap 'rm -rf "$keys"' EXIT
export VEYRA_VKM_PUBLIC_KEY="$keys/pub"
openssl genpkey -algorithm ED25519 -out "$keys/key"
openssl pkey -in "$keys/key" -pubout -out "$keys/pub"
sh build.sh
sha256sum build/veyra.elf >build/kernel.sha
sh modules/build.sh input
sh modules/build.sh queue
sh modules/build.sh amdgpu
build/vkm-catalog build/amdgpu.vkm build/input.vkm build/queue.vkm
build/vkm-catalog build/input.vkm build/queue.vkm
cp build/input.vkm build/bad.vkm
printf '\177' | dd of=build/bad.vkm bs=1 seek=8 conv=notrunc status=none
VEYRA_VKM_PRIVATE_KEY="$keys/key" sh modules/sign.sh build/input.vkm build/queue.vkm build/bad.vkm
boot() {
    status=0
    VEYRA_TRUSTED_INPUT="$1" timeout 12 sh run.sh >build/vkm.log 2>&1 || status=$?
    cat build/vkm.log
    test "$status" = 124
    grep -F "$2" build/vkm.log
}
boot build/bad.vkm 'VKM rejected'
VEYRA_VKM_IMAGES=build/queue.vkm:build/input.vkm python3 tests/vkm-input.py
sha256sum -c build/kernel.sha
