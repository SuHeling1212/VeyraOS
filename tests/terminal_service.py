"""Real EL0 Terminal objects, native scripting, permission and chunking."""
import os, signal, subprocess as sp, tempfile
from pathlib import Path

def timeout(*_):raise TimeoutError("terminal service stalled")
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);disk=root/'disk.raw';src=root/'app.vir';app=root/'app.bin'
    (root/'terminal.vir').write_text(Path('sdk/terminal.vir').read_text())
    first="""
import "terminal.vir"
s=new terminal.Session()
assert(s.execute("x=42").text=="42\\n")
assert(s.execute("object("+string(s.id())+").name()").text=="terminal\\n")
r=s.execute(".devices.serial.name()")
assert(r.status==2 and r.text=="object unavailable\\n")
r=s.execute("v=\\\"\\\"; for (i=0;i<200;i++) { v+=\\\"猫\\\" }; v")
assert(r.succeeded() and #string.encode(r.text)==601)
assert(string.slice(r.text,0,1)=="猫")
io.println(CPU.invoke(7))
io.println(s.id())
CPU.invoke(3)
assert(s.execute("x").text=="42\\n")
assert(s.close() and s.close())
io.println("first isolated")
"""
    second="""
import "terminal.vir"
s=new terminal.Session()
assert(s.execute("x").status==2)
assert(s.execute("x=17").text=="17\\n")
io.println(CPU.invoke(7))
io.println(s.id())
other=CPU.invoke(3)
r=s.execute("object("+string(other)+").name()")
assert(r.status==2 and r.text=="object unavailable\\n")
assert(s.execute("x").text=="17\\n")
io.println("second isolated")
"""
    for i,code in enumerate([first,second]):
        src.write_text(code)
        sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
        sp.run(['python3','tools/install.py',disk,str(i),app],check=True)
    with sp.Popen(['./run.sh'],env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_CPUS='4'),
                  stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        def read():
            line=vm.stdout.readline().strip();print(line,flush=True);return line
        def tx(data):
            vm.stdin.write(b'\x1d'+data);vm.stdin.flush()
        def query(cmd):
            tx(b':'+cmd.encode()+b'\n');return read()
        try:
            signal.alarm(90)
            while b'K15 recovery' not in read():pass
            tx(b'0');p1=int(read());t1=int(read())
            tx(b'1');p2=int(read());t2=int(read())
            assert t1!=t2 and t1<256
            assert query(f'.processes.p{p1}.terminal').startswith(b'Terminal terminal #')
            assert query(f'.processes.p{p2}.terminal').startswith(b'Terminal terminal #')
            tx(b'i1'+bytes([t1]))
            assert read()==b'queued'
            assert read()==b'second isolated'
            assert read()==b'app exited'
            tx(b'i0x');assert read()==b'queued'
            assert read()==b'first isolated'
            assert read()==b'app exited'
            assert query(f'.processes.p{p1}.terminal')==b'object unavailable'
            assert query('.system.memory').startswith(b'Memory memory #')
            assert query('field nonKernelHeapPages')==b'0'
            print('native Terminal sessions, private output, UTF-8 fragmentation, ACL and reclamation OK')
        finally:
            signal.alarm(0);vm.terminate()
