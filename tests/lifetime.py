"""Kill QEMU before and after the last selection closes. Keep the same disk."""
from fixture import control, packet, query as query_request
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError("last-reference test stalled")

source = """
func selectNote(op) {
    Shared.store(512,1)
    Shared.store(513,65)
    return CPU.invoke(op)
}
if CPU.invoke(6)==0 {
    assert(CPU.invoke(62001)==1)
    id=selectNote(13)
    if id==0 { id=selectNote(12) }
    assert(id>0)
    io.println(id)
    io.println(CPU.invoke(17)-1)
    cmd=CPU.invoke(3)
    if cmd==87 {
        worker=CPU.invoke(5)
        assert(worker>0)
        assert(CPU.invoke(65536+worker)==1)
        assert(CPU.invoke(17)==2)
        assert(CPU.invoke(4)==1)
        io.println("held")
        CPU.invoke(3)
        assert(CPU.invoke(92)==1)
        assert(CPU.invoke(92)==0)
        io.println("closed")
    }
    CPU.invoke(3)
} else {
    assert(selectNote(13)>0)
    assert(CPU.invoke(18)==2)
    assert(CPU.invoke(92)==1)
    Shared.store(513,66)
    if CPU.invoke(13)==0 { assert(CPU.invoke(12)>0) }
}
"""

def boot(expected, action):
    with sp.Popen(["./run.sh"], env=dict(os.environ, VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE, stdout=sp.PIPE) as vm:
        def send(keys):
            vm.stdin.write(control(keys))
            vm.stdin.flush()
        def expect(want):
            got=vm.stdout.readline().strip()
            assert got==want,(got,want)
        try:
            signal.alarm(40)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            send(b'0')
            identity=int(vm.stdout.readline())
            expect(str(expected).encode())
            if action:
                send(b'i0W')
                expect(b'queued')
                expect(b'held')
                if action=='close':
                    send(b'i0X')
                    expect(b'queued')
                    expect(b'closed')
                if action=='kill':
                    send(b'k0')
                    expect(b'killed')
            return identity
        finally:
            vm.kill()
            signal.alarm(0)

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    src=Path(tmp)/'lifetime.vir'
    src.write_text(source)
    app=src.with_suffix('.bin')
    sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
    for action in ('close','kill'):
        disk=Path(tmp)/(action+'.raw')
        sp.run(['python3','tools/install.py',disk,'0',app],check=True)
        first=boot(0,'crash')
        assert boot(0,action)==first
        assert boot(1,None)==first
    print('creation, overlapping references, unrelated snapshot, close and kill OK')
