"""The production scheduler must actually refill a ready secondary while
another secondary is still running, not just expose a native polling API."""
from fixture import control, packet, query as query_request
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError('asymmetric run queues stalled')
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    src=disk.with_suffix('.vir')
    app=disk.with_suffix('.bin')
    src.write_text('''
if CPU.invoke(6)==0 {
    for (i=0;i<24;i++) { assert(CPU.invoke(5)>0) }
    CPU.invoke(1500)
    io.println("asymmetric workers completed")
} else {
    id=CPU.invoke(6)
    if id%2==0 { while true { CPU.yield() } }
    else { while true {} }
}
''')
    env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_CPUS='4',VEYRA_EL1_HEAP='1',VEYRA_RAM_MIB='320',VEYRA_TEST_ASYNC_DISPATCH='1')
    sp.run([env.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
    sp.run(['python3','tools/install.py',disk,'0',app],check=True)
    try:
        sp.run(['./build.sh'],env=env,check=True)
        with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(120)
                for line in vm.stdout:
                    assert b'panic' not in line and b'trap' not in line,line
                    if b'K15 recovery' in line: break
                vm.stdin.write(control('0'))
                vm.stdin.flush()
                observed=False
                finished=False
                for line in vm.stdout:
                    actual=line.strip()
                    print(actual,flush=True)
                    assert b'panic' not in actual and b'trap' not in actual,actual
                    if actual==b'async refill observed': observed=True
                    if actual==b'asymmetric workers completed': finished=True
                    if actual==b'app exited': break
                assert observed and finished,(observed,finished)
                vm.stdin.write(query_request('.system.memory')+query_request('field nonKernelHeapPages'))
                vm.stdin.flush()
                assert vm.stdout.readline().startswith(b'Memory memory #')
                assert int(vm.stdout.readline())==0
                print('asymmetric independent refill and final page recovery verified',flush=True)
            finally:
                signal.alarm(0)
                vm.terminate()
    finally:
        sp.run(['./build.sh'],check=True)
