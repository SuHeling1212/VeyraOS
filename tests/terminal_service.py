"""Removed services fail closed; ordinary compiled processes remain isolated."""
import os, signal, subprocess as sp, tempfile, shutil
from pathlib import Path
from fixture import control,query
signal.signal(signal.SIGALRM,lambda *_: (_ for _ in ()).throw(TimeoutError("native isolation stalled")))
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);disk=root/"disk";src=root/"app.vir";app=root/"app.bin"
    shutil.copy("sdk/objects.vir",root)
    first="""
import "objects.vir"
assert(CPU.invoke(62001)==1)
for op in [280,281,282,283] { assert(CPU.invoke(op)==0) }
x=42
assert(objects.field(1,1)=="")
v=""; for (i=0;i<200;i++) { v+="猫" }
assert(#string.encode(v)==600 and string.slice(v,0,1)=="猫")
io.println(CPU.invoke(7))
CPU.invoke(3)
assert(x==42)
io.println(v)
io.println("first isolated")
"""
    second="""
import "objects.vir"
assert(CPU.invoke(62001)==1)
x=17
io.println(CPU.invoke(7))
other=CPU.invoke(3)
assert(objects.field(other,1)=="")
assert(x==17)
io.println("second isolated")
"""
    for i,code in enumerate([first,second]):
        src.write_text(code)
        sp.run([os.environ.get("VIRELC","../repo/virelc"),"--target","arm64-el0",src,"-o",app],check=True)
        sp.run(["python3","tools/install.py",disk,str(i),app],check=True)
    with sp.Popen(["./run.sh"],env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_CPUS="4"),stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        def read(): return vm.stdout.readline().strip()
        def tx(data): vm.stdin.write(data);vm.stdin.flush()
        try:
            signal.alarm(90)
            while b"K15 recovery" not in read(): pass
            tx(control("0"));p1=int(read())
            tx(control("1"));p2=int(read())
            assert p1!=p2 and p1<256
            tx(query(f".processes.p{p1}.terminal"));assert read()==b"object unavailable"
            tx(control(b"i1"+bytes([p1])))
            assert read()==b"queued" and read()==b"second isolated" and read()==b"app exited"
            tx(control("i0x"));assert read()==b"queued"
            assert read()=="猫".encode()*200
            assert read()==b"first isolated" and read()==b"app exited"
            tx(query(".system.memory"));assert read().startswith(b"Memory memory #")
            tx(query("field nonKernelHeapPages"));assert read()==b"0"
            print("removed terminal ABI denied, native isolation, UTF-8 and reclamation OK")
        finally: signal.alarm(0);vm.terminate()
