import subprocess, signal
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
