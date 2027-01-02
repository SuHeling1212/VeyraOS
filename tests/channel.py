"""Nested terminal channel, backpressure, input routing and teardown."""
from fixture import control, packet, query as query_request
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError('process test stalled')

def command(keys,*lines):
    vm.stdin.write(control(keys))
    vm.stdin.flush()
    for line in lines:
        got=vm.stdout.readline().strip()
        assert got==line.encode(),(keys,got,line)

parent="""
func waitEvent(mask) {
    Shared.store(512,mask)
    Shared.store(513,255)
    Shared.store(514,255)
    return CPU.invoke(93)
}
assert(CPU.invoke(62001)==1)
assert(CPU.invoke(121)==0)
io.println("ready")
CPU.invoke(3)
assert(CPU.invoke(121)>0)
assert(CPU.invoke(111)==0)
Shared.store(513,65)
assert(CPU.invoke(141)==1)
assert(waitEvent(16)==16)
CPU.invoke(1100)
n=0
while n<4097 {
    size=CPU.invoke(131)
    if size==0 { assert(waitEvent(16)==16) }
    for (k=1;k<=size;k++) {
        n++
        if n<=4095 { assert(Shared.load(512+k)==65) }
        else { assert(Shared.load(512+k)==n-4030) }
    }
}
assert(waitEvent(4)==4)
assert(CPU.invoke(111)==1)
assert(CPU.invoke(131)==0)
assert(CPU.invoke(121)>0)
assert(CPU.invoke(151)==1)
assert(CPU.invoke(111)==3)
assert(CPU.invoke(151)==0)
assert(CPU.invoke(121)>0)
io.println("captured")
"""
child="""
assert(CPU.invoke(28)==65)
for (i=1;i<=8;i++) { assert(CPU.invoke(62000+i)==1) }
Shared.store(512,4095)
for (n=1;n<=4095;n++) { Shared.store(512+n,65) }
assert(CPU.invoke(96)==1)
io.print("BC")
"""
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    src=Path(tmp)/'app.vir'
    app=src.with_suffix('.bin')
    for i,source in enumerate([parent,child]):
        src.write_text(source)
        sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
        sp.run(['python3','tools/install.py',disk,str(i),app],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(50)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            for _ in range(2):
                command('0','ready')
                command('e01','updated')
                command('i0x','queued','captured','app exited')
                command('s1','no job')
            print('captured output, input, wrap, termination and parent exit OK')
        finally:
            vm.terminate()
            signal.alarm(0)
