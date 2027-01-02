#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/raspi4/source
cp kernel/objects.vir build/raspi4/source/objects.vir
cp arch/raspi4/early.vir build/raspi4/source/early.vir
cc=${CROSS_CC:-aarch64-linux-gnu-gcc}
ld=${CROSS_LD:-aarch64-linux-gnu-ld}
objcopy=${CROSS_OBJCOPY:-aarch64-linux-gnu-objcopy}
flags="-O2 -ffreestanding -mgeneral-regs-only -mstrict-align -fno-pic -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables -fno-unwind-tables"
"$cc" $flags -c arch/raspi4/native.c -o build/raspi4/native.o
"$cc" -c arch/arm64/boot.S -o build/raspi4/vectors.o
"${VIRELC:-../repo/virelc}" --target arm64-virt-runtime build/raspi4/source/early.vir -o build/raspi4/veyra.elf --native-object build/raspi4/native.o --native-object build/raspi4/vectors.o --mmu off --allow-hardware uart0 --opt-level "${OPT:-2}"
# The existing Virel ELF ABI has one executable load segment at 0x40080000.
python3 - <<'PY'
import struct
from pathlib import Path
p=Path("build/raspi4/veyra.elf").read_bytes()
assert p[:6]==b'\x7fELF\x02\x01'
assert struct.unpack_from("<Q",p,24)[0]==0x40080000
ph,=struct.unpack_from("<Q",p,32)
count,=struct.unpack_from("<H",p,56)
kind,flags,offset,vaddr,paddr,filesz,memsz=struct.unpack_from("<IIQQQQQ",p,ph)
assert count==1 and kind==1 and flags==5 and vaddr==paddr==0x40080000
assert 0<filesz==memsz<=0x800000 and offset+filesz<=len(p) and filesz%4==0
Path("build/raspi4/payload.bin").write_bytes(p[offset:offset+filesz])
PY
"$cc" $flags -c arch/raspi4/boot.c -o build/raspi4/boot.o
"$cc" -c arch/raspi4/start.S -o build/raspi4/start.o
"$ld" -T arch/raspi4/link.ld build/raspi4/start.o build/raspi4/boot.o -o build/raspi4/boot.elf
"$objcopy" -O binary build/raspi4/boot.elf build/raspi4/kernel8.img
