"""Verify ordinary build uses elastic EL1 and explicit legacy mode still works."""
import os, signal, tempfile, subprocess as sp
from pathlib import Path

def timeout(*_):
    raise TimeoutError('default heap boot stalled')
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    env=dict(os.environ,VEYRA_DISK=str(Path(tmp)/'disk.raw'),VEYRA_CPUS='4',VEYRA_RAM_MIB='320')
    try:
        for dynamic in (True,False):
            mode=dict(env)
            mode.pop('VEYRA_EL1_HEAP',None)
            if not dynamic: mode['VEYRA_EL1_HEAP']='0'
            sp.run(['./build.sh'],env=mode,check=True)
            with sp.Popen(['./run.sh'],env=mode,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
                try:
                    signal.alarm(60)
                    for line in vm.stdout:
                        assert b'panic' not in line and b'trap' not in line,line
                        if b'K15 recovery' in line: break
                    vm.stdin.write(b'\x1d:.system.memory\n\x1d:field kernelHeapPages\n\x1d:field kernelReserveFreePages\n')
                    vm.stdin.flush()
                    assert vm.stdout.readline().startswith(b'Memory memory #')
                    pages=int(vm.stdout.readline())
                    reserve=int(vm.stdout.readline())
                    print('default elastic' if dynamic else 'explicit fixed',pages,reserve,flush=True)
                    assert (pages>0 and 0<reserve<=1024) if dynamic else (pages==0 and reserve==0)
                finally:
                    signal.alarm(0)
                    vm.terminate()
    finally:
        sp.run(['./build.sh'],check=True)
