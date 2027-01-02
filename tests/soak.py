"""Repeat creation under competing non-yielding work. Times include host + QEMU."""
from fixture import control, packet, query as query_request
import os, random, signal, statistics, subprocess as sp, tempfile, time
from pathlib import Path

def timeout(*_):
    raise TimeoutError("no progress for 30 seconds")

def command(keys,*expected):
    vm.stdin.write(control(keys))
    vm.stdin.flush()
    for want in expected:
        got=vm.stdout.readline().strip()
        assert got==str(want).encode(),(keys,got,want)

signal.signal(signal.SIGALRM,timeout)
rng=random.Random(715)
samples=[]
count=int(os.environ.get('VEYRA_ROUNDS','1000'))
assert count>=10
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    src=Path(tmp)/'app.vir'
    binary=src.with_suffix('.bin')
    for slots,code in [
        (range(3),'while true {}'),
        (range(3,10),'''n=CPU.invoke(3)+1
assert(CPU.invoke(62000+n)==1)
assert(Shared.load(512*n)==0)
Shared.store(512*n,n)
CPU.yield()
io.println(Shared.load(512*n))''')]:
        src.write_text(code)
        sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',binary],check=True)
        for slot in slots:
            sp.run(['python3','tools/install.py',disk,str(slot),binary],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(30)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            for slot in '012': command(slot)
            for iteration in range(count):
                signal.alarm(30)
                slot=str(rng.randrange(3,10))
                value=rng.randrange(256)
                start=time.monotonic_ns()
                command(slot)
                vm.stdin.write(control(b'i'+slot.encode()+bytes([value])))
                vm.stdin.flush()
                for want in [b'queued',str(value+1).encode(),b'app exited']:
                    got=vm.stdout.readline().strip()
                    assert got==want,(iteration,got,want)
                samples.append((time.monotonic_ns()-start)/1e6)
                if len(samples)%100==0: print('completed',len(samples),flush=True)
            for slot in '012': command('k'+slot,'killed')
            signal.alarm(0)
            k=count//10
            print('QEMU wall ms: count=%d median=%.2f worst=%.2f first10%%=%.2f last10%%=%.2f'%
                  (count,statistics.median(samples),max(samples),statistics.median(samples[:k]),statistics.median(samples[-k:])))
        finally:
            vm.terminate()
            signal.alarm(0)
