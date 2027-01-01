"""Exercise high disk slots and indexed child ports beyond the digit ABI."""
import os, subprocess as sp, tempfile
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
    assert(CPU.invoke(240)==0)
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
ram = int(os.getenv('VEYRA_RAM_MIB', '512'))
count = min(96,(ram-156)//2)-1
with tempfile.TemporaryDirectory() as tmp:
    disk = Path(tmp)/'scale.raw'
    src = disk.with_suffix('.vir')
    app = disk.with_suffix('.bin')
    env = dict(os.environ, VEYRA_DISK=str(disk))
    for slot, code in [(23,parent.replace('COUNT',str(count))), (257,'CPU.invoke(28)')]:
        src.write_text(code)
        sp.run([env.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
        sp.run(['python3','tools/install.py',disk,str(slot),app],check=True)
    try:
        sp.run(['./build.sh'],env=dict(env,VEYRA_INIT_SLOT='23',VEYRA_INIT_GRANTS='257,'),check=True)
        with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                import signal
                def timeout(*_):
                    raise TimeoutError('capacity test')
                signal.signal(signal.SIGALRM,timeout)
                signal.alarm(120)
                for line in vm.stdout:
                    if b'K15 recovery' in line: break
                for expected in ['init started',str(count),str(count),'app exited']:
                    got=vm.stdout.readline().strip()
                    print(got,flush=True)
                    assert got==expected.encode(),expected
            finally:
                signal.alarm(0)
                vm.terminate()
    finally:
        sp.run(['./build.sh'],check=True)
