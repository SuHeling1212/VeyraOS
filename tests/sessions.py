"""Trusted serial seat. Switch, lock, logout and reboot the same installation."""
from pathlib import Path
import os, signal, subprocess as sp, tempfile

def timeout(*_):
    raise TimeoutError("session stalled")

def cmd(keys,*expected):
    vm.stdin.write(b'\x1d'+keys.encode())
    vm.stdin.flush()
    for value in expected:
        got=vm.stdout.readline().strip()
        assert got==str(value).encode(),(keys,got,value)

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/"disk.raw"
    app=Path(tmp)/"test.bin"
    sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0','tests/sessions.vir','-o',app],check=True)
    sp.run(['python3','tools/install.py',disk,'0',app],check=True)
    for cold in (True,False):
        with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                      stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(45)
                for line in vm.stdout:
                    if b'K15 recovery' in line: break
                cmd('W','local')
                if cold:
                    cmd('0','local',6,'new',1,'ready')
                    cmd('L','locked')
                    cmd('k','locked')
                    cmd('U1','user1')
                    cmd('k0','no job')
                    cmd('i0','no job')
                    cmd('0','user1',6,'new',1,'ready')
                    cmd('w','denied')
                    cmd('!','denied')
                    cmd('U0','local')
                    cmd('i0x','queued',120,'app exited')
                    cmd('U1','user1')
                    cmd('s0','waiting')
                    cmd('T8','setting failed')
                    cmd('T3','updated')
                    cmd('A0','updated')
                    cmd('Q','logged out')
                    cmd('W','locked')
                    cmd('U0','local')
                    cmd('s0','no job')
                else:
                    cmd('U1','user1','user1',3,'known',2,'ready')
                    cmd('A-','updated')
                    cmd('Q','logged out')
                    cmd('U0','local')
                    cmd('0','local',6,'known',2,'ready')
                    cmd('Q','logged out')
                    cmd('U1','user1')
                    cmd('s0','no job')
            finally:
                signal.alarm(0)
                vm.terminate()
    print('profile isolation, session controls, logout, startup and reboot OK')
