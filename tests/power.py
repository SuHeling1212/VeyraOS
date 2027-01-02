"""Reboot inside one VM with an uncommitted counter and a waiting process."""
from fixture import control, packet, query as query_request
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError("power transition stalled")

def command(keys,want):
    vm.stdin.write(control(keys))
    vm.stdin.flush()
    got=vm.stdout.readline().strip()
    assert got==want,(got,want)

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    src=Path(tmp)/'app.vir'
    app=src.with_suffix('.bin')
    src.write_text('io.println(CPU.invoke(2)-1); CPU.invoke(3)')
    sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
    sp.run(['python3','tools/install.py',disk,'0',app],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(50)
            for i in range(1,5):
                for line in vm.stdout:
                    assert b'trap' not in line and b'recovery console' not in line,line
                    if b'K15 recovery' in line: break
                command(b's0',b'no job')
                command(b'0',str(i).encode())
                if i==2: command(b'!s',b'synced')
                if i<4: command(b'!r',b'reset')
            command(b'!o',b'power off')
            assert vm.wait(timeout=8)==0
            print('three warm resets, durable counters and power off OK')
        finally:
            if vm.poll() is None: vm.terminate()
            signal.alarm(0)
