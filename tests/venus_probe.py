"""Verify transport completion on a Venus host. This is NOT a Vulkan render test."""
import os, subprocess as sp, tempfile, signal
from pathlib import Path

def timeout(*_):
    raise TimeoutError("missing Venus transport completion")

signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    env=dict(os.environ, VEYRA_DISK=str(Path(tmp)/"objects"), VEYRA_DEVICES="1",
             VEYRA_VENUS="1", VEYRA_DISPLAY=os.getenv("VEYRA_DISPLAY","sdl,gl=on"))
    sp.run(["./build.sh"],env=env,check=True)
    with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(30)
            for line in vm.stdout:
                print(line.strip(),flush=True)
                assert b"panic" not in line and b"trap" not in line
                if line.strip()==b"Vulkan API version":
                    version=int(vm.stdout.readline().strip())
                    assert version>=4194304
                    assert vm.stdout.readline().strip()==b"Venus transport verified"
                    break
            else: raise AssertionError("no fenced submission")
        finally:
            vm.terminate()
            signal.alarm(0)
