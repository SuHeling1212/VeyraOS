"""Actual guest VkInstance + VkDevice through the negotiated Venus transport."""
import os, subprocess as sp, tempfile, signal, shutil
from pathlib import Path
signal.signal(signal.SIGALRM,lambda *_: (_ for _ in ()).throw(TimeoutError("Vulkan driver stalled")))
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);disk=root/"objects";src=root/"device.vir";app=root/"device.bin"
    shutil.copy("sdk/vulkan.vir",root)
    src.write_text('''
import "vulkan.vir"
ctx=new vulkan.Context()
io.println(ctx.version)
assert(ctx.createDevice())
io.println(ctx.family)
assert(ctx.close())
io.println("Vulkan guest device verified")
''')
    env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_DEVICES="1",VEYRA_VENUS="1",VEYRA_DISPLAY=os.getenv("VEYRA_DISPLAY","sdl,gl=on"))
    sp.run([env.get("VIRELC","../repo/virelc"),"--target","arm64-el0",src,"-o",app],check=True)
    sp.run(["python3","tools/install.py",disk,"0",app],check=True)
    sp.run(["./build.sh"],env=dict(env,VEYRA_INIT_SLOT="0",VEYRA_INIT_GRAPHICS="1"),check=True)
    with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(90)
            for line in vm.stdout:
                line=line.strip();print(line,flush=True)
                assert b"panic" not in line and b"trap" not in line and b"rejected" not in line and b"uncaught" not in line,line
                if line==b"Vulkan guest device verified": break
            else: raise AssertionError("missing native Vulkan result")
            assert vm.stdout.readline().strip()==b"app exited"
        finally:
            signal.alarm(0);vm.terminate();vm.wait()
