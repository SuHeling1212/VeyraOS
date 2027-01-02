"""Test runtime discovery, read permissions and bounded FDT parsing."""
from fixture import control, packet, query as query_request
import os,signal,struct,subprocess as sp,tempfile,time
from pathlib import Path

def timeout(*_):
    raise TimeoutError("device test stalled")

def command(keys,*expected):
    vm.stdin.write(control(keys))
    vm.stdin.flush()
    for want in expected:
        got=vm.stdout.readline().strip()
        assert got==want,(keys,got,want)

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    disk=root/'disk.raw'
    dtb=root/'board.dtb'
    src=root/'clock.vir'
    app=root/'clock.bin'
    src.write_text("""assert(CPU.invoke(9)==0)
start=CPU.invoke(8)
CPU.invoke(1020)
assert(CPU.invoke(8)>=start+20)
io.println(1)
CPU.invoke(3)
io.println(CPU.invoke(9))
CPU.invoke(3)
assert(CPU.invoke(9)==0)""")
    sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
    sp.run(['python3','tools/install.py',disk,'0',app],check=True)
    sp.run(['qemu-system-aarch64','-machine','virt,gic-version=3,dumpdtb='+str(dtb),'-cpu','cortex-a57','-m','320M','-nodefaults','-display','none','-monitor','none'],check=True)
    real=dtb.read_bytes()
    invalid=bytearray(real)
    struct.pack_into('>I',invalid,36,len(real))
    for mode,description in [('normal',real),('no clock',real.replace(b'arm,pl031',b'arm,xxxxx')),
        ('no disk',real.replace(b'virtio,mmio',b'virtio,xxxx')),('invalid',invalid)]:
        dtb.write_bytes(description)
        before=disk.read_bytes()
        with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DTB=str(dtb),VEYRA_DISK=str(disk)),
                      stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(30)
                for line in vm.stdout:
                    if b'K15 recovery' in line or b'storage unavailable' in line: break
                if mode in ('invalid','no disk'):
                    assert b'storage unavailable' in line,line
                    command('0',b'app rejected')
                else:
                    assert b'K15 recovery' in line,line
                    for _ in range(2):
                        command('0',b'1')
                        message=b'updated' if mode=='normal' else b'no clock'
                        command('t0',message)
                        command('i0x',b'queued')
                        result=int(vm.stdout.readline())
                        if mode=='normal': assert abs(result-1-time.time())<30,result
                        else: assert result==0,result
                        command('v0',message)
                        command('i0x',b'queued',b'app exited')
                print(mode,'OK',flush=True)
            finally:
                vm.terminate()
                signal.alarm(0)
        if mode in ('invalid','no disk'): assert before==disk.read_bytes()
