"""An executable object grant is local to one live process."""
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
assert(CPU.invoke(101)==0)
assert(CPU.invoke(111)==0)
io.println(10)
for (i=1;i<=3;i++) {
    CPU.invoke(3)
    child=CPU.invoke(101)
    assert(child>0 and child!=CPU.invoke(7))
    assert(CPU.invoke(101)==0)
    assert(CPU.invoke(111)==i)
    assert(CPU.invoke(111)==0)
    io.println(20+i)
}
CPU.invoke(3)
assert(CPU.invoke(101)==0)
"""
child="""
assert(CPU.invoke(102)==0)
assert(CPU.invoke(110)==0)
io.println(11)
key=CPU.invoke(3)
if key==70 { io.readKey() }
"""
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    src=Path(tmp)/'app.vir'
    app=src.with_suffix('.bin')
    for i,source in enumerate([parent,child,'io.println(99)']):
        src.write_text(source)
        sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
        sp.run(['python3','tools/install.py',disk,str(i),app],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(50)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            for _ in range(3):
                command('0','10')
                command('e01','updated')
                command('e02','updated')
                command('i0x','queued','11')
                command('i1N','queued','app exited','21')
                command('i0x','queued','11')
                command('i1F','queued','app rejected','22')
                command('i0x','queued','11')
                command('k1','killed','23')
                command('x01','updated')
                command('i0x','queued','app exited')
            command('0','10')
            command('e01','updated')
            command('i0x','queued','11')
            command('k0','killed')
            command('i1N','queued','app exited')
            command('0','10')
            command('k0','killed')
            print('launch grant, revoke, wait, fault, kill and orphan lifetime OK')
        finally:
            vm.terminate()
            signal.alarm(0)
