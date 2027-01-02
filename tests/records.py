from fixture import control, packet, query as query_request
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError("persistent record stalled")

def install(slot):
    sp.run(['python3','tools/install.py',disk,str(slot),app],check=True)

def run(slot,expected,delete=False):
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(35)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            vm.stdin.write(packet(1,bytes([slot])))
            vm.stdin.flush()
            got=vm.stdout.readline().strip()
            assert got==expected,(got,expected)
            identity=int(vm.stdout.readline())
            assert vm.stdout.readline().decode().strip()=='你好𝄞'
            vm.stdin.write(packet(6,bytes([slot,68 if delete else 78])))
            vm.stdin.flush()
            for want in (b'queued',b'app exited'):
                got=vm.stdout.readline().strip()
                assert got==want,(got,want)
            return identity
        finally:
            signal.alarm(0)
            vm.terminate()

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    app=Path(tmp)/'records.bin'
    sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0','tests/records.vir','-o',app],check=True)
    install(0)
    install(1)
    a=run(0,b'created')
    b=run(1,b'created')
    assert a!=b
    assert run(0,b'restored',True)==a
    assert run(0,b'created')>b
    assert run(1,b'restored')==b
    install(1)
    assert run(1,b'created')>b
    print('Unicode record, validation, stable identity, unlink and installation isolation OK')
