"""Exercise automatic managed heap growth and limits."""
from fixture import control, packet, query as query_request
from pathlib import Path
import os, signal, subprocess as sp, tempfile

def timeout(*_):
    raise TimeoutError("heap test stalled")

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    disk=root/'disk.raw'
    for slot,source in enumerate(["tests/heap.vir",root/"limit.vir","tests/trim.vir","tests/gap.vir"]):
        if slot==1: source.write_text("x=array.fill(134217728,1)\nio.println(x[0])")
        sp.run([os.environ.get("VIRELC","../repo/virelc"),"--target","arm64-el0",source,"-o",root/"app.bin"],check=True)
        sp.run(["python3","tools/install.py",disk,str(slot),root/"app.bin"],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(240)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            def command(data,expected=None):
                vm.stdin.write(control(data))
                vm.stdin.flush()
                if expected:
                    line=vm.stdout.readline().strip()
                    assert line==expected,(data,line,expected)

            for _ in range(3):
                command(b"0",b"808")
                assert vm.stdout.readline().strip()==b"app exited"
                command(b"1",b"Virel trap: collection bounds or heap capacity violation")
                assert vm.stdout.readline().strip()==b"app rejected"
                command(b"2")
                peak=int(vm.stdout.readline())
                after=int(vm.stdout.readline())
                print('private KiB before/after GC:',peak*4,after*4,flush=True)
                assert peak>4096 and after<peak//2
                assert vm.stdout.readline().strip()==b"app exited"
                command(b"3")
                peak=int(vm.stdout.readline())
                after=int(vm.stdout.readline())
                print("interior KiB",peak*4,after*4,flush=True)
                assert peak>16384 and after<peak//2
                assert vm.stdout.readline().strip()==b"app exited"
            print("automatic heap growth, worker isolation, live data, limit and recovery OK")
        finally:
            vm.terminate()
            signal.alarm(0)
