import subprocess, signal, os
from pathlib import Path

def timeout(*_):
    raise TimeoutError("boot stalled")
signal.signal(signal.SIGALRM,timeout)
with subprocess.Popen(["./run.sh"],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as vm:
    try:
        signal.alarm(20)
        for line in Path("tests/expected").read_text().splitlines():
            if line=="K14 at":
                state=vm.stdout.readline().decode().strip()
                print(state,flush=True)
                assert state in ("created","restored"), state
            if line=="K15 recovery":
                status=vm.stdout.readline().decode().strip()
                assert status in ("checkpoint","stable"),status
                print(status,flush=True)
            actual=vm.stdout.readline().decode().rstrip("\r\n")
            print(actual,flush=True)
            assert actual==line,(actual,line)
        data="Veyra 串口".encode()+bytes([0,255])
        vm.stdin.write(data)
        vm.stdin.flush()
        assert vm.stdout.read(len(data))==data
        print("UART loopback OK")
        signal.alarm(0)
    finally:
        vm.terminate()

# The root replica test exercises boot and UART only; normal CI still runs the full device path.
if os.environ.get("VEYRA_BOOT_SERIAL_ONLY")=="1":
    raise SystemExit(0)

# Exercise actual input queues and scanout through an isolated QEMU monitor.
import tempfile, socket, json, os, time
with tempfile.TemporaryDirectory() as tmp:
    sock=tmp+'/qmp'
    env=dict(os.environ,VEYRA_DEVICES='1',VEYRA_QMP=sock,VEYRA_DISK=tmp+'/objects')
    with subprocess.Popen(['./run.sh'],env=env,stdin=subprocess.PIPE,stdout=subprocess.PIPE) as vm:
        try:
            signal.alarm(45)
            for line in vm.stdout:
                if b'K15 recovery' in line: break
            def query(cmd,session=b':',fragmented=False):
                vm.stdin.write(b'\x1d'+session)
                if fragmented:
                    # Leave an intentional UART gap while a raw keyboard
                    # event is queued; serial editing must never consume it.
                    vm.stdin.flush()
                    time.sleep(0.05)
                vm.stdin.write(cmd.encode()+b'\n')
                vm.stdin.flush()
                reply=vm.stdout.readline().strip()
                print(cmd,reply,flush=True)
                return reply
            assert query('=2 ** 100')==str(2**100).encode()
            assert query('=(7+5)*2',b';')==b'24'
            assert query('ans')==str(2**100).encode()
            assert query('=x=12; y=x**2; y-1')==b'143'
            assert query('=x',b';')==b'unbound variable'
            assert query('=x/3')==b'4'
            assert query('.devices').startswith(b'Resource devices #')
            assert query('call name')==b'devices'
            assert query('serial').startswith(b'Serial output #')
            assert query('.terminals.secondary',b';').startswith(b'Terminal secondary #')
            keyboard=query('.devices.keyboard')
            mouse=query('.devices.mouse')
            display=query('.devices.display')
            assert keyboard.startswith(b'Keyboard keyboard #')
            assert mouse.startswith(b'Mouse mouse #')
            assert display.startswith(b'Display display #')
            assert query('draw')==b'presented'
            with socket.socket(socket.AF_UNIX) as connection:
                connection.connect(sock)
                wire=connection.makefile('rwb',buffering=0)
                assert 'QMP' in json.loads(wire.readline())
                def qmp(name,**args):
                    wire.write(json.dumps({'execute':name,'arguments':args}).encode()+b'\n')
                    while True:
                        response=json.loads(wire.readline())
                        if 'event' not in response: break
                    assert 'return' in response,response
                qmp('qmp_capabilities')
                qmp('input-send-event',events=[
                    dict(type='key',data=dict(down=True,key=dict(type='qcode',data='a'))),
                    dict(type='rel',data=dict(axis='x',value=7))])
                assert int(query('keyboard',fragmented=True))==(1<<48)+(30<<32)+1
                assert int(query('mouse'))==(2<<48)+7
                vm.stdin.write(b'\x1d[=')  # explicitly select keyboard editing; finish through VirtIO
                vm.stdin.flush()
                for key in ['4','2','ret']:
                    qmp('input-send-event',events=[
                        dict(type='key',data=dict(down=True,key=dict(type='qcode',data=key)))])
                assert vm.stdout.readline().strip()==b'42'
                qmp('screendump',filename=tmp+'/screen.ppm')
                pixels=Path(tmp+'/screen.ppm').read_bytes()
                assert bytes.fromhex('101018') in pixels and bytes.fromhex('5bffd0') in pixels
            print('two sessions, exact arithmetic, input events and GPU scanout OK')
        finally:
            signal.alarm(0)
            vm.terminate()
