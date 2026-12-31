import os, tempfile, struct, signal, subprocess as sp, zlib
from pathlib import Path
def timeout(*_): raise TimeoutError("graph test stalled")
signal.signal(signal.SIGALRM,timeout)
def boot(expected):
    with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as p:
        try:
            signal.alarm(35)
            for line in p.stdout:
                assert b"trap" not in line,line
                if b"K15 recovery" in line: break
            identity=p.stdout.readline().strip()
            assert identity==b"1",identity
            p.stdin.write(b'\x1d0')
            p.stdin.flush()
            for target in [str(expected),str(expected+1),"app exited"]:
                value=p.stdout.readline().decode().strip()
                print(value,flush=True)
                assert value==target,(target,value)
        finally:
            p.terminate()
            signal.alarm(0)

def latest():
    raw=disk.read_bytes()
    found=[]
    for bank in range(2):
        start=(64+32*bank)*4096
        buf=raw[start:start+131072]
        magic,gen,end,crc=struct.unpack('<4I',buf[:16])
        assert magic==0x31525956 and gen%2==bank and 4096<end<=131072
        assert zlib.crc32(buf[:12]+buf[16:end])==crc
        found.append((gen,start))
    return max(found)

with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    env=dict(os.environ,VEYRA_DISK=str(disk))
    src=Path(tmp)/'counter.vir'
    src.write_text('io.println(CPU.invoke(1)-1); io.println(CPU.invoke(2)-1); assert(CPU.invoke(4)==1)')
    app=src.with_suffix('.bin')
    sp.run([env.get('VIRELC','../repo/virelc'),'--target','arm64-el0',str(src),'-o',str(app)],check=True)
    sp.run(['python3','tools/install.py',str(disk),'0',str(app)],check=True)
    try:
        sp.run(['./build.sh'],env=dict(env,VEYRA_TEST_GRAPH='1'),check=True)
        boot(0)
        first,_=latest()
        boot(1)
        gen,offset=latest()
        assert gen==first+1
        with disk.open('r+b') as f:
            f.seek(offset+4100)
            b=f.read(1)
            f.seek(-1,1)
            f.write(bytes([b[0]^1]))
        boot(1)
        assert latest()[0]==gen
        boot(2)
        # A new installation in the same slot has no implicit access to its predecessor.
        sp.run(["python3","tools/install.py",str(disk),"0",str(app)],check=True)
        boot(0)
        print("graph identity, ACL, writeback and rollback OK")
    finally:
        sp.run(['./build.sh'],check=True)
