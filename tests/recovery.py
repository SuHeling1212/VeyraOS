"""Boot fresh QEMU processes on the same file and check both disk generations."""
import os, struct, subprocess, tempfile, zlib
from pathlib import Path

def boot(first,second):
    r=subprocess.run(['python3','tests/boot.py'],env=env,text=True,stdout=subprocess.PIPE,timeout=35)
    print(r.stdout,flush=True)
    r.check_returncode()
    assert first in r.stdout.splitlines() and second in r.stdout.splitlines()

def check(raw,bank):
    data=raw[4096*bank:4096*(bank+1)]
    magic,generation,end,crc=struct.unpack('<4I',data[:16])
    assert magic==0x31525956 and generation%2==bank and 16<=end<=4096
    assert zlib.crc32(data[:12]+data[16:end])==crc
    return generation,data[16:end]

with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    env=dict(os.environ,VEYRA_DISK=str(disk))
    boot('created','checkpoint')
    clean=disk.read_bytes()
    assert check(clean,0)[0]==2 and check(clean,1)[0]==1
    boot('restored','stable')
    assert disk.read_bytes()==clean
    for offset in (0,12,80):
        damaged=bytearray(clean)
        damaged[offset]^=1
        disk.write_bytes(damaged)
        boot('restored','checkpoint')
        assert disk.read_bytes()==clean
    disk.write_bytes(b'X'*8192)
    with subprocess.Popen(['./run.sh'],env=env,stdout=subprocess.PIPE) as p:
        try:
            import signal
            def expired(*args): raise TimeoutError()
            signal.signal(signal.SIGALRM,expired)
            signal.alarm(25)
            for _ in range(20):
                if b'invalid object disk' in p.stdout.readline(): break
            else: raise AssertionError('missing invalid disk error')
        finally:
            signal.alarm(0)
            p.terminate()
    assert disk.read_bytes()==b'X'*8192
    disk.write_bytes(clean)
    try:
        subprocess.run(['./build.sh'],env=dict(env,VEYRA_TEST_GC='1'),check=True)
        boot('restored','stable')
        generation,data=max(check(disk.read_bytes(),i) for i in range(2))
        assert generation==10 and b'Test.' not in data and b'Docs.Note' in data
    finally:
        subprocess.run(['./build.sh'],check=True)
    boot('restored','stable')
    print('recovery and cyclic collection passed')
