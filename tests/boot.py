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
        # No interactive root command path, including the old GS escape.
        import select
        vm.stdin.write(b"\x1d:.system.memory\n")
        vm.stdin.flush()
        assert not select.select([vm.stdout],[],[],.4)[0], "unexpected control channel"
        if os.environ.get("VEYRA_TEST_FIXTURE","0")!="1":
            from fixture import control
            vm.stdin.write(control("0"))
            vm.stdin.flush()
            assert not select.select([vm.stdout],[],[],.4)[0], "test fixture leaked into production"
        print("No privileged shell")
        signal.alarm(0)
    finally:
        vm.terminate()
