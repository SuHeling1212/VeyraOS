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

def read(length):
    result=b''
    while len(result)<length:
        chunk=host.recv(length-len(result))
        assert chunk
        result+=chunk
    return result

guest=bytes.fromhex('525400564559')
peer=bytes.fromhex('020000000001')
src,dst=map(socket.inet_aton,['192.0.2.1','192.0.2.2'])
pack=struct.pack

def send(frame):
    frame=frame.ljust(60,b'\0')
    host.sendall(pack('!I',len(frame))+frame)

def receive():
    size,=struct.unpack('!I',read(4))
    assert 60<=size<=1514
    return read(size)

def check(data):
    data+=b'\0'*(len(data)%2)
    total=sum(struct.unpack('!%dH'%(len(data)//2),data))
    while total>>16:
        total=(total&65535)+(total>>16)
    return (~total)&65535

def packet(i,data,port=4242,flags=0):
    n=8+len(data)
    ip=pack('!BBHHHBBH',69,0,n+20,i,flags,64,17,0)+src+dst
    ip=ip[:10]+pack('!H',check(ip))+ip[12:]
    udp=pack('!HHHH',6000+i,port,n,0)+data
    value=check(src+dst+pack('!HH',17,n)+udp)
    return guest+peer+b'\x08\x00'+ip+udp[:6]+pack('!H',value or 65535)+data

def arp():
    header=pack('!HHH',1,2048,1540)
    send(b'\xff'*6+peer+b'\x08\x06'+header+pack('!H',1)+peer+src+bytes(6)+dst)
    assert receive()==peer+guest+b'\x08\x06'+header+pack('!H',2)+guest+dst+peer+src+bytes(18)

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    app=Path(tmp)/'net.bin'
    for slot,name in enumerate(['udp','bind']):
        sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',f'tests/{name}.vir','-o',app],check=True)
        sp.run(['python3','tools/install.py',disk,str(slot),app],check=True)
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
            command('b0',b'updated')
            command('i0x',b'queued',b'2')
            command('1',b'4')
            command('w1',b'updated')
            command('i1x',b'queued',b'5')
            arp()
            bad=packet(1,b'wrong')
            send(bad[:-1]+b'!')
            send(bad[:24]+bytes(2)+bad[26:])
            send(packet(1,b'wrong',4243))
            send(packet(1,b'wrong',flags=8192))
            send(packet(1,bytes(64))[:-8])
            for i in range(16):
                data=bytes((j+i)%256 for j in range([0,1,513,1472][i%4]))
                send(packet(i,data))
                result=receive()
                assert result[:14]==peer+guest+b'\x08\x00'
                ip=result[14:34]
                assert check(ip)==0 and ip[12:]==dst+src and ip[9]==17
                n=len(data)+8
                assert ip[2:4]==pack('!H',20+n)
                udp=result[34:34+n]
                assert udp[:6]==pack('!HHH',4242,6000+i,n) and udp[8:]==data
                assert udp[6:8]!=bytes(2) and check(dst+src+pack('!HH',17,n)+udp)==0
            assert vm.stdout.readline().strip()==b'3'
            for i in range(6): send(packet(i,bytes([i])))
            arp()
            command('i0x',b'queued',b'7')
            send(packet(0,b'stale'))
            arp()
            command('z0',b'updated')
            command('i1x',b'queued',b'app exited')
            command('i0x',b'queued',b'6')
            command('w0',b'updated')
            command('i0x',b'queued',b'8')
            while True:
                command('s0')
                state=vm.stdout.readline().strip()
                if state==b'waiting': break
                assert state==b'running',state
            command('n0',b'updated',b'app exited')
            print('ARP, UDP checksum, lengths, port ownership, revoke and reuse OK')
        finally:
            vm.terminate()
            signal.alarm(0)
