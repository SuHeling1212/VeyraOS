"""Test real OOM during retirement, reverse-edge and identity rollback."""
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError('retirement OOM recovery stalled')
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    env=dict(os.environ,VEYRA_DISK=str(Path(tmp)/'disk.raw'),VEYRA_EL1_HEAP='1',VEYRA_RAM_MIB='320',VEYRA_TEST_RETIRE_OOM='1')
    try:
        sp.run(['./build.sh'],env=env,check=True)
        with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(360)
                for line in vm.stdout:
                    assert b'panic' not in line and b'trap' not in line,line
                    if b'K15 recovery' in line: break
                for expected in [b'1',b'2',b'3',b'4',b'retirement rollback and retry verified']:
                    actual=vm.stdout.readline().strip()
                    print(actual,flush=True)
                    assert actual==expected,(expected,actual)
                vm.stdin.write(b'\x1d:.system.memory\n\x1d:field nonKernelHeapPages\n')
                vm.stdin.flush()
                assert vm.stdout.readline().startswith(b'Memory memory #')
                assert int(vm.stdout.readline())==0
            finally:
                signal.alarm(0)
                vm.terminate()
    finally:
        sp.run(['./build.sh'],check=True)
