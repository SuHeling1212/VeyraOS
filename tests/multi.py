"""Exercise the normal kernel, unmodified, with ten independent disk applications."""
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError("scheduler stalled")

def expect(*lines):
    for line in lines:
        got = vm.stdout.readline().strip()
        assert got == line.encode(), (got, line)

def command(keys, *lines):
    vm.stdin.write(b'\x1d' + keys.encode())
    vm.stdin.flush()
    expect(*lines)

signal.signal(signal.SIGALRM, timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk = Path(tmp)/'disk.raw'
    src = Path(tmp)/'app.vir'
    binary = src.with_suffix('.bin')
    for slots, code in [
        ([0], 'while true {}'),
        ([1], 'CPU.invoke(1300); io.println(77); CPU.invoke(3)'),
        ([2], 'CPU.invoke(3); CPU.invoke(321); CPU.invoke(3); io.println(CPU.invoke(322))'),
        ([3], 'CPU.invoke(3); io.readKey()'),
        (range(4,10), 'io.println(CPU.invoke(3))'),
    ]:
        src.write_text(code)
        sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',
                str(src),'-o',str(binary)], check=True)
        for slot in slots:
            sp.run(['python3','tools/install.py',str(disk),str(slot),str(binary)],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ, VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(45)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            command('0')
            command('0','app rejected')
            command('h0','high')
            command('l0','normal')
            command('1')
            command('s1','sleeping')
            expect('77')
            command('3')
            for i in [2,*range(4,10)]:
                command(str(i))
                command('s'+str(i),'waiting')
            command('s1','waiting')
            command('s3','waiting')
            command('i3x','queued','app rejected')
            command('i1x','queued','app exited')
            command('c24','connected')
            command('i2x','queued','65','app exited')
            command('4')
            command('s4','waiting')
            command('i2x','queued','0','app exited')
            command('p4','paused')
            command('i4Z','queued')
            command('s4','paused')
            command('r4','resumed','90','app exited')
            for i in range(5,10):
                command('k'+str(i),'killed')
            command('k0','killed')
            command('s0','no job')
            for i in range(30):
                command('9')
                command('i9A','queued','65','app exited')
            print("preemption, sleep, fault, IPC, stale capability and reuse OK")
        finally:
            vm.terminate()
            signal.alarm(0)
