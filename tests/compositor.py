"""Real independent EL0 apps: explicit opt-in, crop/blit, input routing."""
from fixture import control, packet, query as query_request
from pathlib import Path
import os, signal, subprocess as sp, tempfile, socket, json

def timeout(*_): raise TimeoutError('compositor stalled')
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);disk=root/'disk.raw';src=root/'app.vir';app=root/'app.bin'
    (root/'graphics.vir').write_text(Path('sdk/graphics.vir').read_text())
    compositor="""
import "graphics.vir"
desktop=new graphics.Surface(320,200)
desktop.fill(1122867)
io.println(CPU.invoke(7))
CPU.invoke(3)
assert(desktop.focused())
assert(desktop.nextClient(0)==0)
io.println("none")
CPU.invoke(3)
sid=desktop.nextClient(0)
assert(sid>0 and desktop.nextClient(sid)==0)
assert(desktop.clientSize(sid)==8*65536+8)
assert(not desktop.blit(sid,319,199,0,0,2,2))
assert(desktop.getPixel(319,199)==1122867)
assert(desktop.blit(sid,10,20,2,3,4,3))
assert(desktop.getPixel(10,20)==11259375)
assert(desktop.getPixel(13,22)==11259375)
assert(desktop.getPixel(14,22)==1122867)
assert(desktop.present())
assert(desktop.route(sid,1,281603825729537))
assert(desktop.route(sid,2,562949953421319))
io.println("composed")
CPU.invoke(3)
assert(desktop.nextClient(0)==0)
assert(not desktop.blit(sid,0,0,0,0,1,1))
assert(not desktop.route(sid,1,1))
io.println("revoked")
CPU.invoke(3)
"""
    client="""
import "graphics.vir"
s=new graphics.Surface(8,8)
s.fill(255)
for (y=3;y<6;y++) { for (x=2;x<6;x++) { s.pixel(x,y,11259375) } }
io.println(s.id())
CPU.invoke(3)
assert(not s.focused() and not s.present())
assert(s.manager()>0 and s.share(s.manager()))
io.println("shared")
CPU.invoke(3)
assert(s.routedKeyboard()==281603825729537 and s.routedMouse()==562949953421319)
assert(s.routedKeyboard()==0 and s.keyboard()==0)
assert(s.getPixel(2,3)==11259375 and s.getPixel(0,0)==255)
assert(s.unshare())
io.println("unshared")
CPU.invoke(3)
"""
    outsider="""
import "graphics.vir"
s=new graphics.Surface(8,8)
s.fill(16711680)
assert(not s.present() and not s.focused())
io.println(s.id())
CPU.invoke(3)
assert(s.nextClient(0)==0 and s.routedKeyboard()==0)
io.println("outsider denied")
"""
    monitor=os.environ.get('VEYRA_BOOT_SERIAL_ONLY')!='1'
    sock=str(root/'qmp')
    if monitor:
        compositor=compositor.replace('assert(desktop.route(sid,1,281603825729537))','key=desktop.keyboard(); assert(key==281603825729537); assert(desktop.route(sid,1,key))').replace('assert(desktop.route(sid,2,562949953421319))','mouse=desktop.mouse(); assert(mouse==562949953421319); assert(desktop.route(sid,2,mouse))')
    for i,code in enumerate([compositor,client,outsider]):
        src.write_text(code)
        sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
        sp.run(['python3','tools/install.py',disk,str(i),app],check=True)
    env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_DEVICES='1',VEYRA_CPUS='4')
    if monitor:env['VEYRA_QMP']=sock
    with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        def read():
            line=vm.stdout.readline().strip();print(line,flush=True);return line
        def tx(keys):
            vm.stdin.write(control(keys));vm.stdin.flush()
        def query(cmd):
            tx(b':'+cmd.encode()+b'\n');return read()
        def signal_app(slot,*expect):
            tx(b'i'+str(slot).encode()+b'x');assert read()==b'queued'
            for want in expect: assert read()==want
        try:
            signal.alarm(90)
            while b'K15 recovery' not in read(): pass
            tx(b'0');manager=int(read())
            tx(b'1');client_id=int(read())
            tx(b'2');outsider_id=int(read())
            assert client_id!=outsider_id
            assert query(f'gui {manager}')==b'1'
            signal_app(0,b'none')
            signal_app(1,b'shared')
            if monitor:
                with socket.socket(socket.AF_UNIX) as connection:
                    connection.connect(sock)
                    wire=connection.makefile('rwb',buffering=0)
                    assert 'QMP' in json.loads(wire.readline())
                    def qmp(name,**args):
                        wire.write(json.dumps({'execute':name,'arguments':args}).encode()+b'\n')
                        while True:
                            response=json.loads(wire.readline())
                            if 'event' not in response:break
                        assert 'return' in response,response
                    qmp('qmp_capabilities')
                    qmp('input-send-event',events=[
                        dict(type='key',data=dict(down=True,key=dict(type='qcode',data='a'))),
                        dict(type='rel',data=dict(axis='x',value=7))])
                    signal_app(0,b'composed')
                    qmp('screendump',filename=str(root/'screen.ppm'))
                    ppm=(root/'screen.ppm').read_bytes()
                    assert bytes.fromhex('112233')*8 in ppm and bytes.fromhex('abcdef')*4 in ppm
            else: signal_app(0,b'composed')
            signal_app(2,b'outsider denied',b'app exited')
            signal_app(1,b'unshared')
            signal_app(0,b'revoked')
            signal_app(1,b'app exited')
            signal_app(0,b'app exited')
            assert query('.system.memory').startswith(b'Memory memory #')
            assert query('field nonKernelHeapPages')==b'2048'  # only the pinned 8 MiB scanout
            print('two independent rendered surfaces, private composition, routed input, revoke and cleanup OK')
        finally:
            signal.alarm(0);vm.terminate()
