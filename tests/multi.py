"""Exercise the normal kernel, unmodified, with ten independent disk applications."""
from fixture import control, packet, query as query_request
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError("scheduler stalled")

def expect(*lines):
    for line in lines:
        got = vm.stdout.readline().strip()
        assert got == line.encode(), (got, line)

def command(keys, *lines):
    vm.stdin.write(control(keys))
    vm.stdin.flush()
    expect(*lines)

def wait_for_input(slot):
    # Printing a newline and writing shared memory are separate events.
    # Synchronize on the next blocking receive before revoking the mapping.
    while True:
        command('s'+str(slot))
        state=vm.stdout.readline().strip()
        if state==b'waiting': return
        assert state==b'running',state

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
        ([4], """assert(CPU.invoke(62000)==0)
                 assert(CPU.invoke(62257)==0)
                 assert(CPU.invoke(62256)==1)
                 assert(CPU.invoke(62256)==0)
                 assert(Shared.load(131072)==0)
                 Shared.store(131072,999)
                 assert(CPU.invoke(63256)==1)
                 assert(CPU.invoke(62256)==1)
                 assert(Shared.load(131072)==0)
                 Shared.store(131072,789)
                 assert(CPU.invoke(64256)==0)
                 io.println(41)
                 CPU.invoke(3)
                 io.println(CPU.invoke(64256))
                 CPU.invoke(3)
                 io.println(Shared.load(131072))"""),
        ([5], """CPU.invoke(3)
                 io.println(Shared.load(131072))
                 Shared.store(131072,123)
                 CPU.invoke(3)
                 io.println(Shared.load(131072))"""),
        (range(6,10), 'io.println(CPU.invoke(3))'),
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
            # First-touch faults may precede the sleep syscall.
            while True:
                command('s1')
                state=vm.stdout.readline().strip()
                if state==b'sleeping': break
                assert state==b'running',state
            expect('77')
            command('3')
            command('4','41')
            for i in [2,*range(5,10)]:
                command(str(i))
                wait_for_input(i)
            command('s1','waiting')
            command('s3','waiting')
            command('i3x','queued','app rejected')
            command('i1x','queued','app exited')
            command('m45','connected')
            command('i4x','queued','1')
            command('i5x','queued','789')
            wait_for_input(5)
            command('u4','unmapped')
            command('i5x','queued','app rejected')
            command('i4x','queued','123','app exited')
            command('4','41')
            command('5')
            command('m45','connected')
            command('i4x','queued','1')
            command('i5x','queued','789')
            wait_for_input(5)
            command('k4','killed')
            command('i5x','queued','app rejected')
            command('c26','connected')
            command('i2x','queued','65','app exited')
            command('6')
            wait_for_input(6)
            command('i2x','queued','0','app exited')
            command('p6','paused')
            command('i6Z','queued')
            command('s6','paused')
            command('r6','resumed','90','app exited')
            for i in range(7,10):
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
