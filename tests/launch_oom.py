"""Fail each real EL1 launch transaction, check rollback, and retry a worker."""
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError('launch OOM recovery stalled')
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    src=disk.with_suffix('.vir')
    app=disk.with_suffix('.bin')
    src.write_text('''
if CPU.invoke(6)==0 {
    assert(CPU.invoke(5)==0)
    h=CPU.invoke(5)
    assert(h>0)
    assert(CPU.invoke(65536+h)==1)
    io.println("worker rollback verified")
}
''')
    env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_EL1_HEAP='1',VEYRA_RAM_MIB='320',VEYRA_TEST_LAUNCH_OOM='1')
    sp.run([env.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
    sp.run(['python3','tools/install.py',disk,'0',app],check=True)
    try:
        sp.run(['./build.sh'],env=env,check=True)
        with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(360)
                for line in vm.stdout:
                    assert b'panic' not in line and b'trap' not in line,line
                    if b'K15 recovery' in line: break
                for expected in [b'1',b'2',b'3',b'4',b'launch rollback verified',b'worker rollback verified',b'app exited']:
                    actual=vm.stdout.readline().strip()
                    print(actual,flush=True)
                    assert actual==expected,(expected,actual)
                vm.stdin.write(b'\x1d:.system.memory\n\x1d:field nonKernelHeapPages\n')
                vm.stdin.flush()
                assert vm.stdout.readline().startswith(b'Memory memory #')
                assert int(vm.stdout.readline())==0
                print("non-kernel physical pages after retry and exit: 0",flush=True)
            finally:
                signal.alarm(0)
                vm.terminate()
    finally:
        sp.run(['./build.sh'],check=True)
