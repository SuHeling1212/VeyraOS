"""EL0 buffer, object identity, exclusive lease, input and exit cleanup."""
from fixture import control, packet, query as query_request
import os, signal, subprocess as sp, tempfile, json, socket
from pathlib import Path

def timeout(*_):
    raise TimeoutError("graphics test stalled")
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    disk=root/'disk.raw'
    src=root/'app.vir'
    app=root/'app.bin'
    (root/'graphics.vir').write_text(Path('sdk/graphics.vir').read_text())
    for i,source in enumerate([Path('tests/graphics.vir').read_text(), """
assert(CPU.invoke(62001)==1)
Shared.store(513,8)
Shared.store(515,8)
base=CPU.invoke(260)
assert(base>=4)
assert(CPU.invoke(261)==0 and CPU.invoke(263)==0 and CPU.invoke(264)==0)
io.println(CPU.invoke(7))
CPU.invoke(3)
assert(CPU.invoke(261)==0 and CPU.invoke(263)==0 and CPU.invoke(264)==0)
io.println("second denied")
""","""
import "graphics.vir"
s=new graphics.Surface(16,8)
assert(s.width()==16 and s.height()==8 and s.isOpen())
s.fill(graphics.rgb(1,2,3))
s.pixel(15,7,graphics.rgb(5,6,7))
assert(s.getPixel(0,0)==66051 and s.getPixel(15,7)==329223)
assert(not s.focused() and not s.present())
bad=false
try { s.pixel(16,0,0) } catch failure { bad=true }
assert(bad)
assert(s.close() and s.close() and not s.isOpen())
assert(graphics.eventValue(4294967295)==-1)
io.println("SDK passed")
""","""
import "graphics.vir"
s=graphics.fullScreen()
s.fill(1193046)
assert(s.getPixel(1919,1079)==1193046)
io.println("fault with live pixels")
// Shared slot 256 is unmapped even with a full HD pixel window.
io.println(Shared.load(256*512))
"""]):
        src.write_text(source)
        sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
        sp.run(['python3','tools/install.py',disk,str(i),app],check=True)
    env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_DEVICES='1',VEYRA_CPUS='4')
    monitor=os.environ.get('VEYRA_BOOT_SERIAL_ONLY')!='1'
    sock=str(root/'qmp')
    if monitor: env['VEYRA_QMP']=sock
    with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        def read():
            line=vm.stdout.readline().strip()
            print(line,flush=True)
            return line
        def tx(text):
            vm.stdin.write(text);vm.stdin.flush()
        def query(cmd):
            tx(query_request(cmd))
            return read()
        try:
            signal.alarm(90)
            while b'K15 recovery' not in read(): pass
            assert query('.system.memory').startswith(b'Memory memory #')
            baseline=query('field nonKernelHeapPages')
            tx(control(b'0'))
            first=int(read())
            tx(control(b'1'))
            second=int(read())
            assert first!=second
            assert query(f'.processes.p{first}.surface').startswith(b'Surface surface #')
            assert query('field width')==b'320'
            assert query('field height')==b'200'
            assert query('field active')==b'true'
            assert query(f'gui {first}')==b'1'
            assert query('keyboard')==b'input leased'
            tx(control(b'i0x'))
            assert read()==b'queued'
            assert read()==b'presented by EL0'
            tx(control(b'i1x'))
            assert read()==b'queued'
            assert read()==b'second denied'
            assert read()==b'app exited'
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
                    qmp('screendump',filename=str(root/'screen.ppm'))
                    ppm=(root/'screen.ppm').read_bytes()
                    assert bytes.fromhex('112233')*8 in ppm and bytes.fromhex('abcdef')*8 in ppm
                    qmp('input-send-event',events=[
                        dict(type='key',data=dict(down=True,key=dict(type='qcode',data='a'))),
                        dict(type='rel',data=dict(axis='x',value=7))])
            tx(control(b'i0x'))
            assert read()==b'queued'
            key=int(read());mouse=int(read())
            if monitor:
                assert key==(1<<48)+(30<<32)+1,key
                assert mouse==(2<<48)+7,mouse
            else: assert key==0 and mouse==0
            assert query('gui 0')==b'1'
            tx(control(b'i0x'))
            assert read()==b'queued'
            assert read()==b'surface reopened'
            assert read()==b'app exited'
            assert query(f'.processes.p{first}.surface')==b'object unavailable'
            tx(control(b'2'))
            assert read()==b'SDK passed'
            assert read()==b'app exited'
            assert query('.system.memory').startswith(b'Memory memory #')
            assert query('field nonKernelHeapPages')==baseline
            tx(control(b'3'))
            assert read()==b'fault with live pixels'
            assert read()==b'app rejected'
            assert query('.system.memory').startswith(b'Memory memory #')
            assert query('field nonKernelHeapPages')==baseline
            print('EL0 graphics, isolated surface, input lease and reclamation OK')
        finally:
            signal.alarm(0);vm.terminate()
