"""Run the real EL0 workspace app with production kernel and a disposable named disk.
Capture QEMU scanout before/after navigation; no host-generated UI images."""
from pathlib import Path
import os,subprocess as sp, json, tempfile,time,signal

def timeout(*_):raise TimeoutError('workspace boot/input stalled')
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);disk=root/'objects.raw';serial=root/'serial.log'
    sp.run(['apps/workspace/build.sh'],check=True)
    sp.run(['python3','tools/deploy.py',disk,'install','workspace','build/workspace.bin'],check=True)
    sp.run(['python3','tools/deploy.py',disk,'boot','workspace','--graphics','--inspect'],check=True)
    env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_SERIAL_LOG=str(serial),VEYRA_DEVICES='1',VEYRA_CPUS='4')
    sp.run(['./build.sh'],check=True,env=env)
    with sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(120)
            def qmp(name,**args):
                vm.stdin.write(json.dumps({'execute':name,'arguments':args}).encode()+b'\n');vm.stdin.flush()
                while True:
                    answer=json.loads(vm.stdout.readline())
                    if 'event' not in answer:break
                assert 'return' in answer,answer
                return answer['return']
            def wait_for(marker,minimum=1):
                while vm.poll() is None:
                    data=serial.read_bytes() if serial.exists() else b''
                    assert b'EL1 panic' not in data and b'app rejected' not in data,data
                    if data.count(marker)>=minimum:return data
                    time.sleep(.05)
                raise AssertionError('guest terminated')
            assert 'QMP' in json.loads(vm.stdout.readline())
            qmp('qmp_capabilities')
            wait_for(b'init started')
            def capture(name,prev=None):
                path=Path('build',name+'.ppm').resolve()
                for _ in range(100):
                    qmp('screendump',filename=str(path));data=path.read_bytes()
                    if b'1920 1080' in data[:80] and bytes.fromhex('41dab7')*4 in data and len(set(data[-6220800:]))>10 and data!=prev:
                        print(name,len(data),flush=True);return data
                    time.sleep(.1)
                raise AssertionError(name+' scanout not ready')
            def key(code):
                for down in [True,False]:qmp('input-send-event',events=[dict(type='key',data=dict(down=down,key=dict(type='qcode',data=code)))])
            def pixel(data,x,y):
                assert data[:17]==b'P6\n1920 1080\n255\n'
                start=17+(y*1920+x)*3
                return data[start:start+3]
            first=capture('workspace-root')
            assert pixel(first,52,270)==bytes.fromhex('41dab7')
            key('down');selected=capture('workspace-selected',first)
            assert pixel(selected,52,325)==bytes.fromhex('41dab7') and pixel(selected,52,270)!=bytes.fromhex('41dab7')
            key('ret');child=capture('workspace-child',selected)
            # The first child (devices) actually populated at least six visible rows.
            assert pixel(child,73,606)==bytes.fromhex('41dab7')
            key('backspace');back=capture('workspace-back',child)
            assert back==first, 'return to root did not restore original scanout'
            key('esc');wait_for(b'app exited')
            print('PASS actual 1080p native EL0 workspace, named deployment, object navigation, GPU scanout and exit')
        finally:
            if serial.exists():print(serial.read_text(errors='replace'),flush=True)
            vm.terminate();vm.wait(timeout=5);signal.alarm(0)
