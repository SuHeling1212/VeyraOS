"""Recovery must not initialize over a damaged disk."""
import os, signal, struct, subprocess as sp, tempfile, zlib
from pathlib import Path

def timeout(*_):
    raise TimeoutError("no recovery console")

def rescue(image, reason):
    env=dict(os.environ, VEYRA_DISK=str(disk), VEYRA_DISKLESS=str(int(image is None)))
    if image is not None:
        disk.write_bytes(image)
    with sp.Popen(['./run.sh'], stdin=sp.PIPE, stdout=sp.PIPE, env=env) as vm:
        try:
            signal.alarm(25)
            for line in vm.stdout:
                if line.strip()==reason: break
                assert b'K15' not in line, line
            assert vm.stdout.readline().strip()==b'recovery console'
            vm.stdin.write(b'OK\n\x1d0')
            vm.stdin.flush()
            assert vm.stdout.readline().strip()==b'OK'
            assert vm.stdout.readline().strip()==b'app rejected'
        finally:
            vm.terminate()
            signal.alarm(0)
    if image is None: assert not disk.exists()
    else: assert disk.read_bytes()==image
    print(reason.decode(), 'OK')

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'objects.raw'
    rescue(None,b'disk unavailable')
    rescue(bytes(4096),b'disk unavailable')
    rescue(b'X'*8192,b'invalid object disk')
    raw=bytearray(524288)
    raw[262144:]=b'X'*262144
    rescue(raw,b'invalid graph banks')
    header=struct.pack('<III',0x31525956,1,18)
    body=b'\x05\x00'
    raw[393216:393234]=header+struct.pack('<I',zlib.crc32(header+body))+body
    rescue(raw,b'truncated record')
