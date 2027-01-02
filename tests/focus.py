"""Exclusive foreground and focus changes."""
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
assert(CPU.invoke(97)==0)
io.println("display")
Shared.store(512,32)
Shared.store(513,255)
Shared.store(514,255)
assert(CPU.invoke(93)==32)
assert(CPU.invoke(97)==1)
assert(CPU.invoke(257)==1)
assert(CPU.invoke(3)==2)
CPU.invoke(1050)
io.println("intact")
Shared.store(512,32)
assert(CPU.invoke(93)==32)
assert(CPU.invoke(97)==0)
CPU.invoke(3)
"""
child="""
assert(CPU.invoke(62001)==1)
io.println("writer")
assert(CPU.invoke(3)==1)
Shared.store(512,1)
Shared.store(513,88)
assert(CPU.invoke(26)==0)
assert(CPU.invoke(258)==1)
io.println("background")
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
            command('0','display')
            command('1','writer')
            command('c01','connected')
            command('c10','connected')
            command('f0','attached','intact')
            command('','detached','background','app exited')
            command('i0x','queued','app exited')
            print('foreground acquisition, background backpressure and detach OK')
        finally:
            vm.terminate()
            signal.alarm(0)
