"""A completed background snapshot must not include later unsaved edits."""
from fixture import control, packet, query as query_request
import os, signal, struct, subprocess as sp, tempfile, zlib
from pathlib import Path

def timeout(*_):
    raise TimeoutError("asynchronous checkpoint stalled")

def boot(expected,sync):
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(45)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            assert vm.stdout.readline().strip()==b'1'
            vm.stdin.write(control('0'))
            vm.stdin.flush()
            for want in (expected,expected+2,2):
                got=vm.stdout.readline().strip()
                assert got==str(want).encode(),(got,want)
            if sync:
                vm.stdin.write(control('!s'))
                vm.stdin.flush()
                assert vm.stdout.readline().strip()==b'synced'
        finally:
            vm.kill()
            signal.alarm(0)
    data=disk.read_bytes()
    for offset in (262144,393216):
        bank=data[offset:offset+131072]
        magic,gen,end,crc=struct.unpack('<4I',bank[:16])
        assert magic==0x31525956 and 4096<end<=131072
        assert crc==zlib.crc32(bank[:12]+bank[16:end])

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'objects.raw'
    src=Path(tmp)/'snap.vir'
    app=src.with_suffix('.bin')
    src.write_text("""assert(CPU.invoke(11)==0)
io.println(CPU.invoke(1)-1)
CPU.invoke(2)
assert(CPU.invoke(10)==1)
assert(CPU.invoke(11)==1)
io.println(CPU.invoke(2)-1)
while CPU.invoke(11)==1 { CPU.yield() }
io.println(CPU.invoke(11))
CPU.invoke(3)""")
    sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
    sp.run(['python3','tools/install.py',disk,'0',app],check=True)
    try:
        sp.run(['./build.sh'],env=dict(os.environ,VEYRA_TEST_GRAPH='1'),check=True)
        boot(0,False)
        boot(1,True)
        boot(3,False)
        boot(4,False)
        print('in-flight edits, completed snapshots, sync and forced restarts OK')
    finally:
        sp.run(['./build.sh'],check=True)
