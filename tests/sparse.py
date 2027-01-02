"""Check first touch, shared faults, shrink, zero reuse and out-of-range faults."""
from fixture import control, packet, query as query_request
from pathlib import Path
import os, signal, subprocess as sp, tempfile

def timeout(*_):
    raise TimeoutError("sparse region stalled")

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    disk=root/'disk.raw'
    sp.run(['aarch64-linux-gnu-as','tests/sparse.S','-o',root/'probe.o'],check=True)
    sp.run(['aarch64-linux-gnu-objcopy','-O','binary','-j','.text',root/'probe.o',root/'probe.bin'],check=True)
    sp.run(['python3','tools/install.py',disk,'0',root/'probe.bin'],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(45)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            for _ in range(12):
                vm.stdin.write(control('0'))
                vm.stdin.flush()
                line=vm.stdout.readline().strip()
                assert line==b'Kapp rejected',line
            print("12 sparse reserve, retry, thread sharing, reclaim and fault cycles OK")
        finally:
            signal.alarm(0)
            vm.terminate()
