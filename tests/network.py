"""A local socket pair is the entire network. No external routes."""
from fixture import control, packet, query as query_request
from pathlib import Path
import os,signal,socket,struct,subprocess as sp,tempfile

def timeout(*_):
    raise TimeoutError('network stalled')

def command(keys,*expected):
    vm.stdin.write(control(keys))
    vm.stdin.flush()
    for want in expected:
        got=vm.stdout.readline().strip()
        assert got==want,(keys,got,want)

def deliver(length,seed):
    data=b'\xff'*6+bytes.fromhex('02000000000188b5')+bytes((i+seed)%256 for i in range(length-14))
    host.sendall(struct.pack('!I',length)+data)
    return data

def read(length):
    result=b''
    while len(result)<length:
        chunk=host.recv(length-len(result))
        assert chunk
        result+=chunk
    return result

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    app=Path(tmp)/'net.bin'
    sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0','tests/network.vir','-o',app],check=True)
    sp.run(['python3','tools/install.py',disk,'0',app],check=True)
    host,wire=socket.socketpair()
    host.settimeout(10)
    fd=wire.fileno()
    with host,wire,sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_NET_FD=str(fd)),
                    stdin=sp.PIPE,stdout=sp.PIPE,pass_fds=(fd,)) as vm:
        try:
            signal.alarm(45)
            for line in vm.stdout:
                assert b'panic' not in line,line
                if b'K15 recovery' in line: break
            command('0',b'1')
            command('n0',b'updated')
            deliver(60,0)
            command('i0x',b'queued',b'2')
            command('w0',b'updated')
            command('i0x',b'queued')
            for i in range(32):
                n=(60,512,1024,1514)[i%4]
                packet=deliver(n,i)
                assert struct.unpack('!I',read(4))[0]==n
                assert read(n)==packet[:6]+bytes.fromhex('525400564559')+packet[12:]
            assert vm.stdout.readline().strip()==b'3'
            command('z0',b'updated')
            deliver(60,42)
            command('i0x',b'queued',b'app exited')
            print('32 local Ethernet round trips, receive-only, full access and revoke OK')
        finally:
            vm.terminate()
            signal.alarm(0)
