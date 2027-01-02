import os, signal, subprocess as sp, tempfile, shutil
from pathlib import Path

with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    disk=root/"disk"
    env=dict(os.environ, VEYRA_DISK=str(disk), VEYRA_CPUS="4")
    shutil.copy("sdk/applications.vir",root)
    def install(slot,source):
        src=root/"app.vir"
        src.write_text(source)
        sp.run([env.get("VIRELC","../repo/virelc"),"--target","arm64-el0",src,"-o",root/"app.bin"],check=True)
        sp.run(["python3","tools/install.py",disk,str(slot),root/"app.bin"],check=True)
    install(0,'''import "applications.vir"
id=applications.next(0)
if id==0 { io.println("empty catalog view") }
else {
    assert(applications.name(id)=="worker")
    a=applications.launch(id)
    b=applications.launch(id)
    assert(a>0 and b>0 and a!=b)
    assert(applications.pause(b) and applications.resume(b))
    assert(applications.stop(a) and applications.stop(b))
    while applications.nextProcess(0)!=0 { CPU.invoke(1001) }
    io.println("two instances retired")
}''')
    install(1,'while true { CPU.invoke(1001) }')
    def boot(expected,**options):
        sp.run(["./build.sh"],env=dict(env,**options),check=True)
        with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(60)
                for line in vm.stdout:
                    print(line.strip(),flush=True)
                    assert b"panic" not in line and b"trap" not in line
                    assert b"init unavailable" not in line
                    if expected in line: return
                raise AssertionError(expected)
            finally:
                signal.alarm(0)
                vm.terminate()
    opts=dict(VEYRA_INIT_SLOT="0",VEYRA_INIT_NAMED_GRANTS="worker")
    boot(b"catalog committed",VEYRA_CATALOG="install:worker:1")
    boot(b"two instances retired",**opts)
    boot(b"catalog committed",VEYRA_CATALOG="remove:worker")
    boot(b"empty catalog view",**opts)
