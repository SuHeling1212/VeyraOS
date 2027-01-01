"""Boot an ordinary native EL0 GUI manager, launch named app instances,
compose their surfaces and route input. This is a substrate probe, not a desktop."""
import os, signal, subprocess as sp, tempfile, socket, json
from pathlib import Path

def timeout(*_):raise TimeoutError("desktop substrate stalled")
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);disk=root/'disk.raw';src=root/'app.vir';app=root/'app.bin'
    for lib in ('applications','graphics','terminal'):
        (root/(lib+'.vir')).write_text(Path('sdk/'+lib+'.vir').read_text())
    monitor=os.environ.get('VEYRA_BOOT_SERIAL_ONLY')!='1'
    manager="""
import "graphics.vir"
import "applications.vir"
import "terminal.vir"
desktop=new graphics.Surface(320,200)
assert(desktop.focused())
desktop.fill(1122867)
term=new terminal.Session()
assert(term.execute("0.1+0.2==0.3").text=="true\\n")
kid=applications.next(0)
assert(kid>0 and applications.name(kid)=="viewer")
assert(applications.next(kid)==0)
assert(applications.name(kid+2)=="" and applications.launch(kid+2)==0)
assert(term.execute("object("+string(kid)+").name()").status==2)
assert(term.execute("object("+string(kid-1)+").name()").status==2)
p1=applications.launch(kid)
p2=applications.launch(kid)
assert(p1>0 and p2>0 and p1!=p2)
assert(applications.nextProcess(0)==p1 and applications.nextProcess(p1)==p2)
assert(applications.status(p1)==1 and applications.status(p2)==1)
assert(applications.pause(p2) and applications.status(p2)==2)
assert(applications.resume(p2) and applications.status(p2)==1)
a=0; b=0
while a==0 or b==0 {
    a=desktop.nextClient(0)
    if a>0 { b=desktop.nextClient(a) }
    CPU.invoke(1001)
}
assert(a!=b and desktop.clientSize(a)==20*65536+10 and desktop.clientSize(b)==20*65536+10)
assert(desktop.blit(a,10,20,0,0,20,10) and desktop.blit(b,40,20,0,0,20,10))
assert(desktop.getPixel(10,20)==11259375 and desktop.getPixel(40,20)==11259375)
assert(desktop.getPixel(30,20)==1122867 and desktop.present())
io.println("desktop substrate ready")
io.println(CPU.invoke(7))
CPU.invoke(3)
assert(applications.next(0)==0 and applications.launch(kid)==0)
packet=281603825729537
ROUTE
assert(desktop.route(a,1,packet))
while desktop.nextClient(0)==a or (applications.status(p1)!=0 and applications.status(p2)!=0) { CPU.invoke(1001) }
assert(applications.status(p1)==0 or applications.status(p2)==0)
if applications.status(p1)==1 { assert(applications.stop(p1)) }
if applications.status(p2)==1 { assert(applications.stop(p2)) }
while applications.nextProcess(0)!=0 { CPU.invoke(1001) }
assert(desktop.nextClient(0)==0)
assert(desktop.close() and term.close())
io.println("desktop substrate shutdown")
""".replace('ROUTE','packet=desktop.keyboard();assert(packet==281603825729537)' if monitor else '')
    viewer="""
import "graphics.vir"
import "terminal.vir"
s=new graphics.Surface(20,10)
s.fill(11259375)
term=new terminal.Session()
assert(term.execute("func twice(n) { return n*2 }; twice(21)").text=="42\\n")
assert(s.manager()>0 and s.share(s.manager()))
assert(not s.present())
while s.routedKeyboard()==0 { CPU.invoke(1001) }
assert(s.close() and term.close())
"""
    def install(slot,code):
        src.write_text(code)
        sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
        return int(sp.check_output(['python3','tools/install.py',disk,str(slot),app,'--show-id']))
    install(0,manager);vid=install(1,viewer);hidden=install(2,'io.println("UNAUTHORIZED")')
    env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_DEVICES='1',VEYRA_CPUS='4')
    def read(vm):
        line=vm.stdout.readline().strip();print(line,flush=True);return line
    def boot(vm):
        while b'K15 recovery' not in read(vm): pass
    def query(vm,cmd):
        vm.stdin.write(b'\x1d:'+cmd.encode()+b'\n');vm.stdin.flush();return read(vm)
    # Set up the durable catalog only once. The next boot must mount it
    # and configure the designated GUI program without manual grants.
    with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(60);boot(vm)
            a=int(query(vm,f'install viewer 1 {vid}'))
            b=int(query(vm,f'install hidden 2 {hidden}'))
            assert b==a+2
        finally:signal.alarm(0);vm.terminate()
    try:
        sp.run(['./build.sh'],env=dict(env,VEYRA_INIT_SLOT='0',VEYRA_INIT_GRAPHICS='1',VEYRA_INIT_NAMED_GRANTS='viewer'),check=True)
        sock=str(root/'qmp')
        if monitor:env['VEYRA_QMP']=sock
        with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            def tx(data):
                vm.stdin.write(b'\x1d'+data);vm.stdin.flush()
            try:
                signal.alarm(120);boot(vm)
                assert read(vm)==b'init started'
                assert read(vm)==b'desktop substrate ready'
                manager_id=int(read(vm))
                assert query(vm,f'execrevoke {manager_id} viewer')==b'1'
                if monitor:
                    with socket.socket(socket.AF_UNIX) as connection:
                        connection.connect(sock)
                        wire=connection.makefile('rwb',buffering=0)
                        assert 'QMP' in json.loads(wire.readline())
                        def qmp(name,**args):
                            wire.write(json.dumps({'execute':name,'arguments':args}).encode()+b'\n')
                            while True:
                                answer=json.loads(wire.readline())
                                if 'event' not in answer:break
                            assert 'return' in answer,answer
                        qmp('qmp_capabilities')
                        qmp('screendump',filename=str(root/'screen.ppm'))
                        ppm=(root/'screen.ppm').read_bytes()
                        assert bytes.fromhex('112233')*8 in ppm and bytes.fromhex('abcdef')*20 in ppm
                        qmp('input-send-event',events=[dict(type='key',data=dict(down=True,key=dict(type='qcode',data='a')))])
                tx(b'i0x');assert read(vm)==b'queued'
                assert read(vm)==b'app exited'
                assert read(vm)==b'desktop substrate shutdown'
                assert read(vm)==b'app exited'
                assert query(vm,'.system.memory').startswith(b'Memory memory #')
                assert query(vm,'field nonKernelHeapPages')==b'0'
                print('pinned auto-start, named grants, two native GUI instances, compositor, terminal, route, termination and zero page leak OK')
            finally:signal.alarm(0);vm.terminate()
    finally:
        sp.run(['./build.sh'],check=True)
