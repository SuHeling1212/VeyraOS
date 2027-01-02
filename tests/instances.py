"""Repeated launch from one image into independent terminals."""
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
assert(CPU.invoke(62001)==1)
assert(CPU.invoke(171)==0)
io.println("ready")
CPU.invoke(3)
for (i=0;i<9;i++) { assert(CPU.invoke(171)==i+1) }
extra=CPU.invoke(171)
if extra>0 { assert(extra==10); assert(CPU.invoke(171)==0); assert(CPU.invoke(159)==1); assert(CPU.invoke(119)==3) }
first=CPU.invoke(180)
assert(first>0 and CPU.invoke(181)!=first)
for (i=0;i<9;i++) {
    Shared.store(513,65+i)
    assert(CPU.invoke(140+i)==1)
}
for (i=0;i<9;i++) {
    while CPU.invoke(130+i)==0 { CPU.yield() }
    assert(Shared.load(513)==65+i)
    assert(CPU.invoke(150+i)==1)
    assert(CPU.invoke(110+i)==3)
    assert(CPU.invoke(180+i)==0)
}
assert(CPU.invoke(171)==1)
assert(CPU.invoke(180)!=first)
io.println("instances")
"""
child="""
assert(CPU.invoke(62001)==1)
Shared.store(513,CPU.invoke(28))
Shared.store(512,1)
assert(CPU.invoke(26)==1)
CPU.invoke(28)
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
                command('i0x','queued','instances','app exited')
                command('s1','no job')
            print('nine concurrent instances, independent channels and reuse OK')
        finally:
            vm.terminate()
            signal.alarm(0)
