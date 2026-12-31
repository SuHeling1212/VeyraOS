"""Exercise automatic managed heap growth and limits."""
from pathlib import Path
import os, signal, subprocess as sp, tempfile

def timeout(*_):
    raise TimeoutError("heap test stalled")

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    disk=root/'disk.raw'
    for slot,source in enumerate(["tests/heap.vir",root/"limit.vir"]):
        if slot: source.write_text("x=array.fill(2100000,1)\nio.println(x[0])")
        sp.run([os.environ.get("VIRELC","../repo/virelc"),"--target","arm64-el0",source,"-o",root/"app.bin"],check=True)
        sp.run(["python3","tools/install.py",disk,str(slot),root/"app.bin"],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(60)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            def command(data,expected=None):
                vm.stdin.write(b'\x1d'+data)
                vm.stdin.flush()
                if expected:
                    line=vm.stdout.readline().strip()
                    assert line==expected,(data,line,expected)

            for _ in range(3):
                command(b"0",b"808")
                assert vm.stdout.readline().strip()==b"app exited"
                command(b"1",b"Virel trap: collection bounds or heap capacity violation")
                assert vm.stdout.readline().strip()==b"app rejected"
            print("automatic heap growth, worker isolation, live data, limit and recovery OK")
        finally:
            vm.terminate()
            signal.alarm(0)
