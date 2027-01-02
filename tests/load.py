from fixture import control, packet, query as query_request
import os, tempfile, subprocess as sp, signal, hashlib
from pathlib import Path
image=Path("build/veyra.elf")
def digest(): return hashlib.sha256(image.read_bytes()).digest()
def timeout(*_): raise TimeoutError("app stalled")
signal.signal(signal.SIGALRM,timeout)
before=digest()
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    for i,source in enumerate(['io.println(42)','CPU.yield(); io.println("独立程序")','io.println(7)','io.readKey()']):
        src=Path(tmp)/'app.vir'
        src.write_text(source)
        app=src.with_suffix('.bin')
        sp.run([os.environ.get("VIRELC","../repo/virelc"),"--target","arm64-el0",str(src),"-o",str(app)],check=True)
        sp.run(["python3","tools/install.py",str(disk),str(i),str(app)],check=True)
    with disk.open('r+b') as f:
        f.seek((128+2*513+1)*4096)
        f.write(b'fail')
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(35)
            for line in vm.stdout:
                print(line.decode().strip(),flush=True)
                if b'K15 recovery' in line: break
            for slot,expected in [(0,['42','app exited']),(1,['独立程序','app exited']),(2,['app rejected']),(9,['app rejected']),(3,['app rejected']),(0,['42','app exited'])]:
                vm.stdin.write(packet(1,bytes([slot])))
                vm.stdin.flush()
                for want in expected:
                    got=vm.stdout.readline().decode().strip()
                    print(slot,got,flush=True)
                    assert want==got,(want,got)
        finally:
            vm.terminate()
            signal.alarm(0)
assert digest()==before
