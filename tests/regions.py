"""Exercise private region resizing, exhaustion, release and EL0 faults."""
from fixture import control, packet, query as query_request
from pathlib import Path
import os, signal, subprocess as sp, tempfile

def timeout(*_):
    raise TimeoutError("regions test stalled")

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    disk=root/'disk.raw'
    ram=int(Path('build/ram-mib').read_text())
    sp.run(['aarch64-linux-gnu-as','--defsym', 'extents='+str((ram-86)//2), 'tests/regions.S','-o',root/'probe.o'],check=True)
    sp.run(['aarch64-linux-gnu-objcopy','-O','binary','-j','.text',root/'probe.o',root/'probe.bin'],check=True)
    for i in range(3):
        sp.run(['python3','tools/install.py',disk,str(i),root/'probe.bin'],check=True)
    sp.run([os.environ.get("VIRELC","../repo/virelc"),"--target","arm64-el0","tests/regions.vir","-o",root/"worker.bin"],check=True)
    sp.run(["python3","tools/install.py",disk,"3",root/"worker.bin"],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(60)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            def command(data,expected=None):
                vm.stdin.write(control(data))
                vm.stdin.flush()
                if expected:
                    line=vm.stdout.readline().strip()
                    assert line==expected,(data,line,expected)

            def waiting(slot):
                while True:
                    command(b's'+slot)
                    line=vm.stdout.readline().strip()
                    if line==b'waiting': return
                    assert line==b'running',(slot,line)

            for _ in range(3):
                for slot in (b'0',b'1',b'2'):
                    command(slot)
                    waiting(slot)
                for i,slot in enumerate((b'0',b'1',b'2'),1):
                    command(b'i'+slot+bytes([i]),b'queued')
                    waiting(slot)
                for slot in (b'1',b'0',b'2'):
                    command(b'i'+slot+b'x',b'queued')
                    if slot==b"2":
                        waiting(slot)
                        command(b"i2x",b"queued")
                    expected=b'app rejected' if slot==b'2' else b'app exited'
                    line=vm.stdout.readline().strip()
                    assert line==expected,(slot,line,expected)
            command(b"3",b"app exited")
            print('private expansion, exhausted pool, zero reuse, shrink and fault isolation OK')
        finally:
            vm.terminate()
            signal.alarm(0)
