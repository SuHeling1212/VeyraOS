#!/bin/sh
set -eu
# Use a disposable checkout.
sed -i 's|// VKM test cycle|assert(native.moduleCycle()==1)\nio.println("VKM rebound")|' kernel/main.vir
export VEYRA_VKM=1 VEYRA_DEVICES=1 VEYRA_DISKLESS=1
sh build.sh
sha256sum build/veyra.elf >build/kernel.sha
sh modules/build.sh
cp build/input.vkm build/bad.vkm
printf '\002' | dd of=build/bad.vkm bs=1 seek=8 conv=notrunc status=none
boot() {
    status=0
    VEYRA_TRUSTED_INPUT="$1" timeout 12 sh run.sh >build/vkm.log 2>&1 || status=$?
    cat build/vkm.log
    test "$status" = 124
    grep -F "$2" build/vkm.log
}
boot build/bad.vkm 'VKM rejected'
boot build/input.vkm 'VKM rebound'
sha256sum -c build/kernel.sha
