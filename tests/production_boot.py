"""A default image must not contain or run the previous boot fixtures."""
import os, signal, subprocess as sp, tempfile, select
from pathlib import Path
from fixture import control

env={k:v for k,v in os.environ.items() if not k.startswith("VEYRA_TEST_") and not k.startswith("VEYRA_INIT_")}
env.pop("VEYRA_PRESSURE",None)
env.pop("VEYRA_CATALOG",None)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/"disk"
    env.update(VEYRA_DISK=str(disk),VEYRA_DEVICES="0",VEYRA_CPUS="1")
    sp.run(["./build.sh"],env=env,check=True)
    assert Path("build/test-selfboot").read_text().strip()=="0"
    assert Path("build/test-fixture").read_text().strip()=="0"
    assert not Path("build/probe.bin").exists()
    symbols=sp.check_output(["aarch64-linux-gnu-nm","build/enter.o"])
    assert b"stageProbe" not in symbols
    with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.signal(signal.SIGALRM,lambda *_: (_ for _ in ()).throw(TimeoutError("production boot")))
            signal.alarm(30)
            lines=[]
            for raw in vm.stdout:
                line=raw.strip();lines.append(line)
                if line==b"K15 recovery": break
            else: raise AssertionError("production boot failed")
            assert lines==[b"K1 VeyraOS EL1",b"K13 VirtIO",b"K15 recovery"],lines
            vm.stdin.write(b"\x1d:.system.memory\n"+control("0"));vm.stdin.flush()
            assert not select.select([vm.stdout],[],[],.5)[0],"unexpected production test output"
        finally:
            signal.alarm(0);vm.terminate();vm.wait()
    assert b"Docs.Note" not in disk.read_bytes()
    assert b"Docs.Keep" not in disk.read_bytes()
    print("Production boot: no self-test payload, no test commands, no synthetic stored records")
