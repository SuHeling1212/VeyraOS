"""Real disk writes with pre-header and final-flush interruption; cold remount."""
import os, signal, subprocess as sp, tempfile
from pathlib import Path
signal.signal(signal.SIGALRM,lambda *_: (_ for _ in ()).throw(TimeoutError("graph delete stalled")))
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/"disk"
    env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_TEST_FIXTURE="0")
    def boot(stage,expected):
        sp.run(["./build.sh"],env=dict(env,VEYRA_TEST_GRAPH_DELETE=str(stage)),check=True)
        with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(45)
                for line in vm.stdout:
                    line=line.strip();print(line,flush=True)
                    assert b"panic" not in line and b"trap" not in line,line
                    if line==expected: break
                else: raise AssertionError(expected)
            finally:
                signal.alarm(0);vm.kill();vm.wait()
    try:
        boot(1,b"delete failure untouched in memory")
        boot(3,b"old snapshot recovered")
        boot(2,b"delete failure untouched in memory")
        boot(4,b"consistent deleted graph")
        boot(4,b"consistent deleted graph")
    finally: sp.run(["./build.sh"],check=True)
