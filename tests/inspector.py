"""Cold boot a pinned inspector and verify actual scanout changes through QMP."""
import json, os, subprocess as sp, tempfile, time, signal
from pathlib import Path

def expired(*_):
    raise TimeoutError("guest stalled")
signal.signal(signal.SIGALRM, expired)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/"objects"
    sock=tmp+"/monitor"
    env=dict(os.environ, VEYRA_DISK=str(disk), VEYRA_SERIAL_LOG=sock, VEYRA_DEVICES="1",
             VEYRA_CPUS="4", VEYRA_INIT_SLOT="0", VEYRA_INIT_GRAPHICS="1", VEYRA_INIT_INSPECTOR="1")
    sp.run(["examples/inspector/build.sh"],check=True)
    sp.run(["python3","tools/install.py",disk,"0","build/inspector.bin"],check=True)
    sp.run(["./build.sh"],env=env,check=True)
    with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(75)
            def wait_for(marker):
                while vm.poll() is None:
                    data=Path(sock).read_bytes() if Path(sock).exists() else b""
                    assert b"panic" not in data and b"trap" not in data,data
                    if marker in data: return
                    time.sleep(.1)
                raise AssertionError("guest terminated")
            wait_for(b"init started")
            with vm.stdin as wire:
                assert 'QMP' in json.loads(vm.stdout.readline())
                def qmp(name,**args):
                    wire.write(json.dumps(dict(execute=name,arguments=args)).encode()+b'\n')
                    wire.flush()
                    while True:
                        reply=json.loads(vm.stdout.readline())
                        if 'event' not in reply: break
                    assert 'return' in reply,reply
                qmp("qmp_capabilities")
                def capture(name,prev=None):
                    path=Path("build",name+".ppm").resolve()
                    for _ in range(80):
                        time.sleep(.15)
                        qmp("screendump",filename=str(path))
                        image=path.read_bytes()
                        if b'1920 1080' in image[:80] and len(set(image[-6220800:]))>10 and image!=prev:
                            print(name,len(image),flush=True)
                            return image
                    raise AssertionError(name+" unchanged")
                def key(code):
                    for state in [True,False]:
                        qmp("input-send-event",events=[dict(type="key",data=dict(down=state,key=dict(type="qcode",data=code)))])
                first=capture("tree")
                key("down")
                second=capture("selected",first)
                key("ret")
                third=capture("children",second)
                qmp("input-send-event",events=[dict(type="rel",data=dict(axis="x",value=42))])
                fourth=capture("pointer",third)
                key("backspace")
                fifth=capture("back",fourth)
                def click(button):
                    for state in [True,False]:
                        qmp("input-send-event",events=[dict(type="btn",data=dict(button=button,down=state))])
                qmp("input-send-event",events=[dict(type="rel",data=dict(axis="y",value=19))])
                fifth=capture("motion",fifth)
                click("left")
                sixth=capture("click",fifth)
                click("wheel-down")
                capture("scroll",sixth)
                key("esc")
                wait_for(b"app exited")
        finally:
            if Path(sock).exists(): print(Path(sock).read_text(),flush=True)
            vm.terminate()
            signal.alarm(0)
