"""Bounded UART bursts and UTF-8 input across ring wrap."""
from fixture import control, packet, query as query_request
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError("event wait stalled")

source="""
assert(CPU.invoke(62001)==1)
seq=string.encode("编辑𝄞!")
for (i=0;i<4;i++) {
    n=0
    while n<3300 {
        Shared.store(512,1)
        Shared.store(513,255)
        Shared.store(514,255)
        assert(CPU.invoke(93)==1)
        size=CPU.invoke(98)
        assert(size>0 and size<=511 and Shared.load(512)==size)
        for (j=0;j<size;j++) {
            assert(Shared.load(513+j)==seq[n%11])
            n++
        }
    }
    assert(n==3300)
    io.println("ok")
}
CPU.invoke(3)
"""
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    src=disk.with_suffix('.vir')
    app=src.with_suffix('.bin')
    src.write_text(source)
    sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
    sp.run(['python3','tools/install.py',disk,'0',app],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        def send(data):
            vm.stdin.write(data)
            vm.stdin.flush()
        def expect(want):
            got=vm.stdout.readline().strip()
            assert got==want,(got[:80],len(got),want[:80])
        try:
            signal.alarm(40)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            send(control('f0'))
            expect(b'attached')
            for _ in range(4):
                send("编辑𝄞!".encode()*300)
                expect(b'ok')
            send(b'x'*4200)
            expect(b'input overflow: press Ctrl+]')
            send(b'\x1d')
            expect(b'detached')
            send(control('i0x'))
            expect(b'queued')
            expect(b'app exited')
            print('13200 UTF-8 bytes, wrap, overflow and console recovery OK')
        finally:
            vm.terminate()
            signal.alarm(0)
