"""Real UART, bounded and indefinite waits, nonblocking drains and bulk frames."""
from fixture import control, packet, query as query_request
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError("event wait stalled")

source="""
func events(mask,ms) {
    Shared.store(512,mask)
    Shared.store(513,ms%256)
    Shared.store(514,math.floor(ms/256))
    return CPU.invoke(93)
}
assert(CPU.invoke(93)==0)
assert(CPU.invoke(62001)==1)
assert(CPU.invoke(94)==0 and CPU.invoke(95)==0)
assert(events(3,0)==0)
start=CPU.invoke(8)
assert(events(3,30)==0)
assert(CPU.invoke(8)-start>=30)
io.println("waiting")
assert(events(3,65535)==2)
assert(events(2,0)==2 and CPU.invoke(95)==256)
assert(CPU.invoke(95)==0)
io.println("keys")
assert(events(3,65535)==1)
assert(CPU.invoke(94)==1)
assert(events(1,5000)==1)
assert(CPU.invoke(94)==66)
assert(CPU.invoke(96)==0)
for (i=2;i<=8;i++) { assert(CPU.invoke(62000+i)==1) }
Shared.store(512,4095)
for (n=1;n<=4095;n++) { Shared.store(512+n,65) }
Shared.store(4607,255)
assert(CPU.invoke(96)==0)
Shared.store(4607,66)
assert(CPU.invoke(96)==1)
io.println("end")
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
            send(control('0'))
            expect(b'waiting')
            send(control(b'i0\xff'))
            expect(b'queued')
            expect(b'keys')
            send(control('f0'))
            expect(b'attached')
            send(b'\x00A')
            expect(b'A'*4094+b'Bend')
            expect(b'app exited')
            print('event masks, deadlines, IPC, keyboard and 4095-byte frame OK')
        finally:
            vm.terminate()
            signal.alarm(0)
