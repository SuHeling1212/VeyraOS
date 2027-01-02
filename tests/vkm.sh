#!/bin/sh
set -eu
export VEYRA_VKM_TEST=1
export VEYRA_VKM=1 VEYRA_DEVICES=1 VEYRA_DISKLESS=1
mkdir -p build
cc -Wall -Werror tests/vkm-format.c -o build/vkm-format
build/vkm-format
cc -Wall -Werror tests/pci.c -o build/pci
build/pci
cc -Wall -Werror tests/gpu-accounting.c -o build/gpu-accounting
build/gpu-accounting
cc -O2 -Wall -Werror -pthread tests/vkm-lifecycle.c -o build/vkm-lifecycle
build/vkm-lifecycle
python3 tests/vkm-auth.py
keys=$(mktemp -d)
trap 'rm -rf "$keys"' EXIT
export VEYRA_VKM_PUBLIC_KEY="$keys/pub"
openssl genpkey -algorithm ED25519 -out "$keys/key"
openssl pkey -in "$keys/key" -pubout -out "$keys/pub"
sh build.sh
sha256sum build/veyra.elf >build/kernel.sha
sh modules/build.sh
cp build/input.vkm build/bad.vkm
printf '\003' | dd of=build/bad.vkm bs=1 seek=8 conv=notrunc status=none
VEYRA_VKM_PRIVATE_KEY="$keys/key" sh modules/sign.sh build/input.vkm build/queue.vkm build/bad.vkm
boot() {
    status=0
    VEYRA_TRUSTED_INPUT="$1" timeout 12 sh run.sh >build/vkm.log 2>&1 || status=$?
    cat build/vkm.log
    test "$status" = 124
    grep -F "$2" build/vkm.log
}
boot build/bad.vkm 'VKM rejected'
python3 tests/vkm-input.py
sha256sum -c build/kernel.sha
