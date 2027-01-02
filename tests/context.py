"""Check preemption, SVC and clean context reuse with raw AArch64 state."""
from fixture import control, packet, query as query_request
from pathlib import Path
import os, signal, subprocess as sp, tempfile

def timeout(*_):
    raise TimeoutError("context test stalled")

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    disk=root/'disk.raw'
    sp.run(['aarch64-linux-gnu-as','tests/context.S','-o',root/'probe.o'],check=True)
    sp.run(['aarch64-linux-gnu-objcopy','-O','binary','-j','.text',root/'probe.o',root/'probe.bin'],check=True)
    for i in range(2):
        sp.run(['python3','tools/install.py',disk,str(i),root/'probe.bin'],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(30)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            for i in range(5):
                vm.stdin.write(control('0')+control(b'i0\x01')+control('1')+control(b'i1\x02')+control('i0x')+control('i1y'))
                vm.stdin.flush()
                for want in [b'queued']*4+[b'app exited']*2:
                    got=vm.stdout.readline().strip()
                    assert got==want,(got,want)
            print('SIMD, FPCR, FPSR and TLS isolation OK')
        finally:
            vm.terminate()
            signal.alarm(0)
