"""Native shared stacks, Virel workers, joins, fault and process cleanup."""
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):
    raise TimeoutError('thread scheduling stalled')

def run(slot,*lines):
    vm.stdin.write(bytes([29,48+slot]))
    vm.stdin.flush()
    for line in lines:
        got=vm.stdout.readline().strip()
        assert got==line,(slot,got,line)

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    disk=root/'disk.raw'
    app=root/'threads.bin'
    src=root/'app.vir'
    sp.run(['aarch64-linux-gnu-as','tests/threads.S','-o',root/'probe.o'],check=True)
    sp.run(['aarch64-linux-gnu-objcopy','-O','binary','-j','.text',root/'probe.o',app],check=True)
    for slot,source in enumerate([None,Path('tests/threads.vir').read_text(),
        'if CPU.invoke(6)==0 { assert(CPU.invoke(5)>0) } else { while true {} }',
        'if CPU.invoke(6)==0 { c=CPU.invoke(5); assert(c>0); assert(CPU.invoke(65536+c)==2) } else { io.readKey() }',
        'if CPU.invoke(6)==0 { c=CPU.invoke(5); assert(c>0); assert(CPU.invoke(65536+c)==1) } else { CPU.invoke(1020) }']):
        if source:
            src.write_text(source)
            sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
        sp.run(['python3','tools/install.py',disk,str(slot),app],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk)),stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(60)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            for i in range(3):
                for slot in [0,2,3,4]:
                    run(slot,b'app exited')
                ram=int(Path('build/ram-mib').read_text())
                run(1,str(100*(min(96,(ram-156)//2-1)-1)).encode(),b'app exited')
                print('native and managed threads OK',i,flush=True)
        finally:
            vm.terminate()
            signal.alarm(0)
