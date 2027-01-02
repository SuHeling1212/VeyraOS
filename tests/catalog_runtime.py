"""Cold-boot one pinned, scoped EL0 package manager; mutate catalog at runtime."""
import os, shutil, signal, subprocess as sp, tempfile
from pathlib import Path
signal.signal(signal.SIGALRM,lambda *_: (_ for _ in ()).throw(TimeoutError("runtime catalog stalled")))
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);disk=root/"disk";src=root/"probe.vir";app=root/"app.bin"
    shutil.copy("sdk/applications.vir",root)
    shutil.copy("sdk/objects.vir",root)
    env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_CPUS="4")
    def install(slot,code):
        src.write_text(code)
        sp.run([env.get("VIRELC","../repo/virelc"),"--target","arm64-el0",src,"-o",app],check=True)
        return int(sp.check_output(["python3","tools/install.py",disk,str(slot),app,"--show-id"]))
    first=install(1,'''import "applications.vir"
assert(not applications.uninstall("worker"))
assert(applications.lookup("worker")==0)
assert(not applications.grantExecution("worker",CPU.invoke(7),true))
io.println("worker first")
while true { CPU.invoke(1001) }''')
    second=install(2,'''import "applications.vir"
assert(not applications.uninstall("worker"))
io.println("worker second")''')
    # ARM64 machine code: mov x0, #85; svc #1 (UART); mov x0, #10;
    # svc #1; svc #0. Pad past one physical block to test crossing writes.
    asm=root/"upload.S"
    asm.write_text(".text\nmov x0,#85\nsvc #1\nmov x0,#10\nsvc #1\nsvc #0\n.space 4100\n")
    sp.run(["aarch64-linux-gnu-as",asm,"-o",root/"upload.o"],check=True)
    sp.run(["aarch64-linux-gnu-objcopy","-O","binary","-j",".text",root/"upload.o",root/"upload.bin"],check=True)
    payload=(root/"upload.bin").read_bytes()
    assert len(payload)%4==0
    # Generate the zero-filled middle/tail locally in the manager rather
    # than a giant literal, while preserving the assembled bytes exactly.
    program_bytes=[*payload[:20]]
    manager="""
import "applications.vir"
import "objects.vir"
assert(objects.field(1,1)=="")
assert(applications.lookup("worker")==0)
assert(applications.register("worker",1,FIRST+1)==0)
a=applications.register("worker",1,FIRST)
assert(a>0 and applications.lookup("worker")==a)
assert(applications.register("worker",1,FIRST)==0)
assert(applications.launch(a)==0)
assert(applications.grantExecution("worker",CPU.invoke(7),true))
p=applications.launch(a)
assert(p>0)
assert(applications.update("worker",2,SECOND)==0)
assert(not applications.uninstall("worker"))
CPU.invoke(1150)
assert(applications.stop(p))
while applications.status(p)!=0 { CPU.invoke(1001) }
b=applications.update("worker",2,SECOND)
assert(b>0 and a!=b and applications.lookup("worker")==b)
assert(applications.launch(a)==0 and applications.launch(b)==0)
assert(applications.grantExecution("worker",CPU.invoke(7),true))
p=applications.launch(b)
assert(p>0)
while applications.status(p)!=0 { CPU.invoke(1001) }
assert(applications.uninstall("worker"))
assert(applications.lookup("worker")==0 and applications.launch(b)==0)
program=array.fill(LENGTH,0)
head=HEAD
for (i=0;i<#head;i++) { program[i]=head[i] }
if applications.lookup("uploaded")==0 {
    assert(applications.beginUpload("aborted",4,777,#program))
    assert(applications.appendUpload([1,2,3,4]))
    assert(applications.finishUpload()==0)
    assert(applications.abortUpload())
    uid=applications.upload("uploaded",4,778,program)
    assert(uid>0 and applications.lookup("uploaded")==uid)
} else { uid=applications.lookup("uploaded") }
assert(applications.grantExecution("uploaded",CPU.invoke(7),true))
child=applications.launch(uid)
assert(child>0)
while applications.status(child)!=0 { CPU.invoke(1001) }
io.println("runtime catalog complete")
""".replace("FIRST",str(first)).replace("SECOND",str(second)).replace("LENGTH",str(len(payload))).replace("HEAD",str(program_bytes))
    install(0,manager)
    with disk.open("r+b") as f: f.truncate((128+513*5)*4096)
    try:
        sp.run(["./build.sh"],env=dict(env,VEYRA_INIT_SLOT="0",VEYRA_INIT_CATALOG_ADMIN="1"),check=True)
        for i in range(2):
            with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
                try:
                    signal.alarm(90);found=set()
                    for line in vm.stdout:
                        line=line.strip();print(line,flush=True)
                        assert b"panic" not in line and b"trap" not in line and b"rejected" not in line,line
                        found.add(line)
                        if line==b"runtime catalog complete": break
                    assert {b"worker first",b"worker second",b"U",b"runtime catalog complete"}<=found
                finally: signal.alarm(0);vm.terminate();vm.wait()
    finally: sp.run(["./build.sh"],check=True)
