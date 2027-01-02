"""One unmodified kernel boots a pinned, scoped package manager from the disk."""
import os, shutil, signal, subprocess as sp, tempfile, select
from pathlib import Path
signal.signal(signal.SIGALRM,lambda *_: (_ for _ in ()).throw(TimeoutError("deployment stalled")))
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);disk=root/"disk";src=root/"app.vir";app=root/"app.bin"
    for name in ("applications.vir","objects.vir"): shutil.copy(Path("sdk")/name,root)
    env={k:v for k,v in os.environ.items() if not k.startswith("VEYRA_TEST_") and not k.startswith("VEYRA_INIT_")}
    env.pop("VEYRA_CATALOG",None)
    env.update(VEYRA_DISK=str(disk),VEYRA_CPUS="4")
    def deploy(name,code,*options):
        src.write_text(code)
        sp.run([env.get("VIRELC","../repo/virelc"),"--target","arm64-el0",src,"-o",app],check=True)
        sp.run(["python3","tools/deploy.py",disk,"install",name,app,*options],check=True)
    deploy("worker",'''import "applications.vir"
assert(not applications.uninstall("worker"))
assert(applications.lookup("worker")==0)
while true { CPU.invoke(1001) }''')
    asm=root/"upload.S"
    asm.write_text(".text\nmov x0,#85\nsvc #1\nmov x0,#10\nsvc #1\nsvc #0\n.space 4100\n")
    sp.run(["aarch64-linux-gnu-as",asm,"-o",root/"upload.o"],check=True)
    sp.run(["aarch64-linux-gnu-objcopy","-O","binary","-j",".text",root/"upload.o",root/"upload.bin"],check=True)
    payload=(root/"upload.bin").read_bytes()
    manager="""
import "applications.vir"
import "objects.vir"
assert(objects.field(1,1)=="")
id=applications.find("worker")
assert(id>0)
a=applications.launchNamed("worker")
b=applications.launchNamed("worker")
assert(a>0 and b>0 and a!=b)
CPU.invoke(1050)
assert(applications.pause(b) and applications.resume(b))
assert(applications.stop(a) and applications.stop(b))
while applications.nextProcess(0)!=0 { CPU.invoke(1001) }
bytes=array.fill(LENGTH,0)
head=HEAD
for (i=0;i<#head;i++) { bytes[i]=head[i] }
current=applications.lookup("uploaded")
if current==0 {
    current=applications.install("uploaded",bytes)
    assert(current>0)
} else {
    next=applications.replace("uploaded",bytes)
    assert(next>0 and next!=current)
    current=next
}
assert(applications.find("uploaded")==0)
assert(applications.grantExecution("uploaded",CPU.invoke(7),true))
p=applications.launchNamed("uploaded")
assert(p>0)
while applications.nextProcess(0)!=0 { CPU.invoke(1001) }
io.println("named deployment verified")
""".replace("LENGTH",str(len(payload))).replace("HEAD",str(list(payload[:20])))
    deploy("manager",manager,"--reserve","8")
    sp.run(["python3","tools/deploy.py",disk,"boot","manager","--catalog","--grant","worker"],check=True)
    sp.run(["./build.sh"],env=env,check=True)
    def boot(expect):
        with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
            try:
                signal.alarm(90);found=set()
                for raw in vm.stdout:
                    line=raw.strip();print(line,flush=True)
                    assert not any(x in line for x in [b"panic",b"trap",b"uncaught"]),line
                    found.add(line)
                    if line==expect: break
                else: raise AssertionError(expect)
                return found
            finally:
                signal.alarm(0);vm.terminate();vm.wait()
    for i in range(2):
        found=boot(b"named deployment verified")
        assert b"U" in found
    # Replacing the startup image invalidates its old identity/authority;
    # reboot the same ELF without creating a new boot policy.
    deploy("manager",'io.println("incorrect stale boot")',"--replace")
    with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(30)
            for line in vm.stdout:
                if line.strip()==b"K15 recovery": break
            else: raise AssertionError("reboot failed")
            assert not select.select([vm.stdout],[],[],1.5)[0],"stale startup pin executed"
        finally: signal.alarm(0);vm.terminate();vm.wait()
    print("Offline named install, persistent limited boot grant, runtime install and replace, stale pin refusal passed")
