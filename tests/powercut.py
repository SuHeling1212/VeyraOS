"""Stop QEMU before either process exits, then reopen the same image."""
from fixture import control, packet, query as query_request
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError("active checkpoint timed out")

def command(keys, *lines):
    vm.stdin.write(control(keys))
    vm.stdin.flush()
    for want in lines:
        got=vm.stdout.readline().strip()
        assert got==str(want).encode(),(got,want)

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    src=Path(tmp)/'save.vir'
    disk=Path(tmp)/'disk.raw'
    src.write_text("""CPU.invoke(3)
io.println(CPU.invoke(1)-1)
CPU.invoke(2)
io.println(CPU.invoke(4))
CPU.invoke(3)
""")
    binary=src.with_suffix('.bin')
    sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',binary],check=True)
    for i in range(2):
        sp.run(['python3','tools/install.py',disk,str(i),binary],check=True)
    for cycle in range(5):
        with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                      stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(30)
                for line in vm.stdout:
                    if b'K15 recovery' in line: break
                command('0')
                command('1')
                command('i0x','queued',cycle,1)
                if cycle%2==0:
                    command('i1x','queued',cycle//2,1)
                command('s0','waiting')
                command('s1','waiting')
            finally:
                vm.kill()
                signal.alarm(0)
    print('active installations and explicit sync across forced QEMU stops OK')
