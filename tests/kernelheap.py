"""Run the real opt-in Virel allocator beyond 16 MiB, reclaim pages, verify data."""
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError('elastic EL1 heap test stalled')

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    env=dict(os.environ, VEYRA_EL1_HEAP='1', VEYRA_TEST_KERNEL_HEAP='1', VEYRA_RAM_MIB='320', VEYRA_DISK=str(Path(tmp)/'objects'))
    try:
        sp.run(['./build.sh'],env=env,check=True)
        with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(120)
                for line in vm.stdout:
                    assert b'panic' not in line and b'trap' not in line,line
                    if b'K15 recovery' in line: break
                assert vm.stdout.readline().strip()==b'EL1 runtime heap growth and collection'
                before,peak,after=(int(vm.stdout.readline()) for _ in range(3))
                assert peak>before+4096 and after<peak-2048,(before,peak,after)
                print('physical pages before/peak/after EL1 GC:',before,peak,after,flush=True)
                assert vm.stdout.readline().strip()==b'EL1 emergency pool exhausted and recovered'
                print('EL1 emergency pool exhausted and recovered',flush=True)
                assert vm.stdout.readline().strip()==b'EL1 overlapping commit rollback verified'
                print('EL1 overlapping commit rollback verified',flush=True)
                assert vm.stdout.readline().strip()==b'EL1 allocation exception recovered'
                print('EL1 allocation exception recovered',flush=True)
                assert vm.stdout.readline().strip()==b'EL1 failed interior recommit rolled back'
                print('EL1 failed interior recommit rolled back',flush=True)
                assert vm.stdout.readline().strip()==b'EL1 interior heap pages reclaimed and recommitted'
                prior,interior,first,second=(int(vm.stdout.readline()) for _ in range(4))
                assert interior>prior+3000 and first+1500<interior and second+1500<first
                print('interior missing pages before/after GC/first reuse/second reuse:',prior,interior,first,second,flush=True)
            finally:
                signal.alarm(0)
                vm.terminate()
    finally:
        sp.run(['./build.sh'],check=True)
