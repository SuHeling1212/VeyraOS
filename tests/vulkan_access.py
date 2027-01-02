"""Check CPU fallback and reject Venus access by non-graphics EL0."""
import os, subprocess as sp, tempfile, signal
from pathlib import Path

signal.signal(signal.SIGALRM, lambda *_: (_ for _ in ()).throw(TimeoutError("Vulkan access regression stalled")))
for venus, owner in (("0", "1"), ("1", "0")):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        disk, src, app = root / "objects", root / "access.vir", root / "access.bin"
        src.write_text("""
CPU.invoke(62001)
for op in [340,341,342,343,344,345,346,347] {
    if op<345 or op==347 or UNAUTHORIZED { assert(CPU.invoke(op)==0) }
}
io.println("Vulkan access correctly denied")
""".replace("UNAUTHORIZED","true" if owner=="0" else "false"))
        env = dict(os.environ, VEYRA_DISK=str(disk), VEYRA_DEVICES="1",
                   VEYRA_VENUS=venus, VEYRA_INIT_SLOT="0", VEYRA_INIT_GRAPHICS=owner,
                   VEYRA_DISPLAY="sdl,gl=on" if venus=="1" else "none")
        sp.run([env.get("VIRELC","../repo/virelc"),"--target","arm64-el0",src,"-o",app],check=True)
        sp.run(["python3","tools/install.py",disk,"0",app],check=True)
        sp.run(["./build.sh"],env=env,check=True)
        with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(90)
                probe=False
                for raw in vm.stdout:
                    line=raw.strip()
                    print(line,flush=True)
                    assert not any(x in line for x in [b"panic",b"trap",b"uncaught"]),line
                    if line==b"Venus transport verified": probe=True
                    if line==b"Vulkan access correctly denied": break
                else: raise AssertionError("missing access denial")
                assert probe==(venus=="1")
                assert vm.stdout.readline().strip()==b"app exited"
            finally:
                signal.alarm(0)
                vm.terminate()
                vm.wait()
