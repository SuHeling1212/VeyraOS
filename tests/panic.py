import os
from pathlib import Path
import re
import signal
import struct
import subprocess as sp


def timeout(*_):
    raise TimeoutError("no panic diagnostic")


def validate(line, elf, code):
    prefix = rb"EL1 panic ESR ELR FAR MPIDR SPSR SP LR"
    match = re.fullmatch(prefix + rb" ([A-F0-9]{16})"*7, line)
    if not match:
        raise AssertionError(line)
    esr, pc, address, mpidr, spsr, stack, lr = (int(x,16) for x in match.groups())
    if esr >> 26 != 37 or esr & (1 << 6) or address != 0x40e00000:
        raise AssertionError("expected same-EL data abort on guard read")
    if mpidr & 0xff00ffffff or spsr & 31 != 5:
        raise AssertionError("expected primary CPU in EL1h")
    if stack & 15 or not 0x40f00000 <= stack <= 0x41000000:
        raise AssertionError("invalid kernel SP")
    ph, = struct.unpack_from("<Q", elf, 32)
    kind, flags, offset, base, _, size = struct.unpack_from("<IIQQQQ",elf,ph)
    if kind != 1 or flags != 5 or offset+size > len(elf):
        raise AssertionError("invalid executable segment")
    if (pc | lr) & 3 or not base <= lr-4 < base+size or not base+4 <= pc < base+size:
        raise AssertionError("PC or LR outside executable segment")
    start = offset + pc - base - 4
    if len(code)!=12 or struct.unpack_from("<I",code,4)[0]!=0xf9400000:
        raise AssertionError("expected ldr x0,[x0] at probe+4")
    if start+len(code)>offset+size or elf[start:start+len(code)]!=code:
        raise AssertionError("ELR does not identify assembled panic probe")


if __name__ == "__main__":
    signal.signal(signal.SIGALRM,timeout)
    try:
        sp.run(['./build.sh'],env=dict(os.environ,VEYRA_TEST_PANIC='1'),check=True)
        with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISKLESS='1'),stdout=sp.PIPE) as vm:
            try:
                signal.alarm(15)
                line=vm.stdout.readline().rstrip(b'\r\n')
                print(line.decode(),flush=True)
                validate(line,Path('build/veyra.elf').read_bytes(),Path('build/panic.bin').read_bytes())
            finally:
                signal.alarm(0)
                vm.terminate()
    finally:
        sp.run(['./build.sh'],check=True)
