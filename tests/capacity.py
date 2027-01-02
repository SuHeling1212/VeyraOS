"""Exercise high disk slots and indexed child ports beyond the digit ABI."""
from fixture import control, packet, query as query_request
import os, signal, subprocess as sp, tempfile
from pathlib import Path

parent = """
assert(CPU.invoke(62001)==1)
Shared.store(513,256)
assert(CPU.invoke(240)==0)
Shared.store(513,2)
Shared.store(514,1)
assert(CPU.invoke(240)==0)
for (round=0;round<2;round++) {
    Shared.store(513,1)
    Shared.store(514,1)
    for (i=0;i<COUNT;i++) { assert(CPU.invoke(240)==i+1) }
    for (i=0;i<COUNT;i++) {
        Shared.store(512,i)
        assert(CPU.invoke(245)>0)
        assert(CPU.invoke(244)==1)
        assert(CPU.invoke(241)==3)
        assert(CPU.invoke(245)==0)
    }
    io.println(COUNT)
}
"""

def timeout(*_):
    raise TimeoutError('capacity test')
signal.signal(signal.SIGALRM,timeout)

count = 300  # Keep the existing lightweight port test as a separate workload.
# Each child touches a live 4 MiB array before acknowledging readiness.
# Stop only on loader refusal or an actual failed child, then reap and retry.
pressure = """
assert(CPU.invoke(62001)==1)
for (round=0;round<2;round++) {
    live=0
    full=false
    while not full {
        Shared.store(513,2)
        Shared.store(514,1)
        opened=CPU.invoke(240)
        if opened==0 { full=true }
        else {
            assert(opened==live+1)
            Shared.store(512,live)
            ready=false
            while not ready and not full {
                n=CPU.invoke(242)
                if n>0 {
                    if Shared.load(513)==82 { ready=true }
                }
                Shared.store(512,live)
                if CPU.invoke(245)==0 {
                    assert(CPU.invoke(241)==2)
                    full=true
                }
            }
            if ready { live++ }
        }
    }
    io.println(live)
    for (i=0;i<live;i++) {
        Shared.store(512,i)
        assert(CPU.invoke(244)==1)
        assert(CPU.invoke(241)==3)
        assert(CPU.invoke(245)==0)
    }
}
"""
resident = """
a=array.fill(524288,37)
assert(a[524287]==37)
io.print("R")
CPU.invoke(28)
assert(a[0]==37)
"""
with tempfile.TemporaryDirectory() as tmp:
    disk = Path(tmp)/'scale.raw'
    src = disk.with_suffix('.vir')
    app = disk.with_suffix('.bin')
    env = dict(os.environ, VEYRA_DISK=str(disk))
    for slot, code in [(24,pressure),(258,resident),(23,parent.replace('COUNT',str(count))), (257,'CPU.invoke(28)')]:
        src.write_text(code)
        sp.run([env.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
        sp.run(['python3','tools/install.py',disk,str(slot),app],check=True)
    def pool_usage(vm):
        def query(line):
            vm.stdin.write(query_request(line))
            vm.stdin.flush()
            return vm.stdout.readline().strip()
        assert query('.system.memory').startswith(b'Memory memory #')
        return int(query('field nonKernelHeapPages'))

    try:
        # Real physical-page accounting through the same root object API.
        # Compare a no-application boot against complete user-process teardown.
        sp.run(['./build.sh'],env=env,check=True)
        with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(60)
                for line in vm.stdout:
                    if b'K15 recovery' in line: break
                baseline=pool_usage(vm)
                print('baseline non-kernel physical pool pages',baseline,flush=True)
            finally:
                signal.alarm(0)
                vm.terminate()
        sp.run(['./build.sh'],env=dict(env,VEYRA_INIT_SLOT='23',VEYRA_INIT_GRANTS='257,'),check=True)
        with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(300)
                for line in vm.stdout:
                    if b'K15 recovery' in line: break
                for expected in ['init started',str(count),str(count),'app exited']:
                    got=vm.stdout.readline().strip()
                    print(got,flush=True)
                    assert got==expected.encode(),expected
                after=pool_usage(vm)
                print('non-kernel pages after lightweight applications',after,flush=True)
                assert after==baseline,(baseline,after)
            finally:
                signal.alarm(0)
                vm.terminate()
        sp.run(['./build.sh'],env=dict(env,VEYRA_INIT_SLOT='24',VEYRA_INIT_GRANTS='258,'),check=True)
        with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(480)
                for line in vm.stdout:
                    if b'K15 recovery' in line: break
                assert vm.stdout.readline().strip()==b'init started'
                counts=[]
                for turn in range(2):
                    result=vm.stdout.readline().strip()
                    print('resident apps at refusal, round',turn+1,result,flush=True)
                    counts.append(int(result))
                assert min(counts)>0 and abs(counts[0]-counts[1])<=1
                assert vm.stdout.readline().strip()==b'app exited'
                after=pool_usage(vm)
                print('non-kernel pages after resident applications',after,flush=True)
                assert after==baseline,(baseline,after)
            finally:
                signal.alarm(0)
                vm.terminate()
    finally:
        sp.run(['./build.sh'],check=True)
