import os, re, signal, subprocess as sp
from pathlib import Path
import struct

def timeout(*_):
    raise TimeoutError("no panic diagnostic")

signal.signal(signal.SIGALRM,timeout)
try:
    sp.run(['./build.sh'],env=dict(os.environ,VEYRA_TEST_PANIC='1'),check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISKLESS='1'),stdout=sp.PIPE) as vm:
        try:
            signal.alarm(15)
            line=vm.stdout.readline().strip()
            print(line.decode(),flush=True)
            match=re.fullmatch(rb'EL1 panic ESR ELR FAR ([A-F0-9]{16}) ([A-F0-9]{16}) ([A-F0-9]{16})',line)
            assert match
            esr,pc,address=(int(field,16) for field in match.groups())
            assert esr>>26==37 and address==0x40e00000
            elf=Path('build/veyra.elf').read_bytes()
            ph=struct.unpack_from('<Q',elf,32)[0]
            offset,base=struct.unpack_from('<QQ',elf,ph+8)
            code=Path('build/panic.bin').read_bytes()
            start=offset+pc-base-4
            assert code and elf[start:start+len(code)]==code
        finally:
            vm.terminate()
            signal.alarm(0)
finally:
    sp.run(['./build.sh'],check=True)
