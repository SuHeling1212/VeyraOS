"""Real surface allocation, rollback, scanout, isolation and exit reclamation."""
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError("native surface test stalled")
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    env=dict(os.environ,VEYRA_DISK=str(Path(tmp)/'disk.raw'),VEYRA_RAM_MIB='320',
             VEYRA_TEST_SURFACE='1',VEYRA_DEVICES='1',VEYRA_CPUS='4')
    sp.run(['./build.sh'],env=env,check=True)
    with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(90)
            for line in vm.stdout:
                print(line.decode(errors='replace').rstrip(),flush=True)
                assert b'panic' not in line and b'trap' not in line,line
                if b'surface native passed' in line: break
            else: raise AssertionError('guest terminated without success marker')
        finally:
            signal.alarm(0)
            vm.terminate()
