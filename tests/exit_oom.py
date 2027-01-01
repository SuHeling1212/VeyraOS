"""Genuine EL1 OOM during worker reaping and process exit; retry without leaks."""
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError('process exit OOM recovery stalled')
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    src=disk.with_suffix('.vir')
    app=disk.with_suffix('.bin')
    env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_EL1_HEAP='1',VEYRA_RAM_MIB='320',VEYRA_TEST_EXIT_OOM='1')
    programs=[
        '''
if CPU.invoke(6)==0 {
    h=CPU.invoke(5)
    assert(h>0)
    assert(CPU.invoke(65536+h)==1)
    assert(CPU.invoke(65536+h)==0)
}
''',
        'if CPU.invoke(6)==0 { assert(CPU.invoke(5)>0); CPU.yield() } else { while true {} }',
        'assert(2+2==4)',
        'assert(3+3==6)',
    ]
    for slot,program in enumerate(programs):
        src.write_text(program)
        sp.run([env.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
        sp.run(['python3','tools/install.py',disk,str(slot),app],check=True)
    try:
        sp.run(['./build.sh'],env=env,check=True)
        with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(360)
                for line in vm.stdout:
                    assert b'panic' not in line and b'trap' not in line,line
                    if b'K15 recovery' in line: break
                for slot in range(4):
                    vm.stdin.write(bytes([29,48+slot]))
                    vm.stdin.flush()
                    for expected in [str(slot+1).encode(),b'app exited']:
                        got=vm.stdout.readline().strip()
                        print(got,flush=True)
                        assert got==expected,(slot,expected,got)
                    vm.stdin.write(bytes([29,115,48+slot]))
                    vm.stdin.flush()
                    assert vm.stdout.readline().strip()==b'no job'
                    vm.stdin.write(b'\x1d:.system.memory\n\x1d:field nonKernelHeapPages\n')
                    vm.stdin.flush()
                    assert vm.stdout.readline().startswith(b'Memory memory #')
                    assert int(vm.stdout.readline())==0
                print('all deferred exit operations retried; physical pool returned to zero',flush=True)
            finally:
                signal.alarm(0)
                vm.terminate()
    finally:
        sp.run(['./build.sh'],check=True)
