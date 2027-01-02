"""Real Vulkan offscreen programmable pipeline from independent native EL0."""
import os, subprocess as sp, tempfile, signal, shutil, struct, hashlib
from pathlib import Path
signal.signal(signal.SIGALRM,lambda *_: (_ for _ in ()).throw(TimeoutError("Vulkan triangle stalled")))
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);disk=root/"objects";src=root/"draw.vir";app=root/"draw.bin"
    shutil.copy("sdk/vulkan.vir",root)
    words=[]
    for stage in ("vert","frag"):
        shader=root/(stage+".spv")
        sp.run([os.environ.get("GLSLANG","glslangValidator"),"-V",f"tests/shaders/triangle.{stage}","-o",shader],check=True)
        raw=shader.read_bytes()
        words.append(list(struct.unpack("<"+"I"*(len(raw)//4),raw)))
    src.write_text("""
import "vulkan.vir"
ctx=new vulkan.Context()
assert(ctx.createDevice())
pixels=ctx.render(VERT,FRAG,64,64)
assert(#pixels==4096)
green=0; black=0
for pixel in pixels {
    if pixel==4278255360 { green++ }
    else if pixel==4278190080 { black++ }
    else { throw "unexpected Vulkan pixel" }
}
assert(green>1000 and green<1300 and black+green==4096)
assert(pixels[32*64+32]==4278255360 and pixels[0]==4278190080 and pixels[4095]==4278190080)
io.println(green)
io.println(black)
assert(ctx.close())
io.println("Vulkan triangle readback and teardown verified")
""".replace("VERT",str(words[0])).replace("FRAG",str(words[1])))
    env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_DEVICES="1",VEYRA_VENUS="1",VEYRA_DISPLAY=os.getenv("VEYRA_DISPLAY","sdl,gl=on"))
    sp.run([env.get("VIRELC","../repo/virelc"),"--target","arm64-el0",src,"-o",app],check=True)
    sp.run(["python3","tools/install.py",disk,"0",app],check=True)
    sp.run(["./build.sh"],env=dict(env,VEYRA_INIT_SLOT="0",VEYRA_INIT_GRAPHICS="1"),check=True)
    with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(180)
            for line in vm.stdout:
                line=line.strip();print(line,flush=True)
                assert b"panic" not in line and b"trap" not in line and b"uncaught" not in line,line
                if line==b"Vulkan triangle readback and teardown verified": break
            else: raise AssertionError("missing native rendered pixels")
            assert vm.stdout.readline().strip()==b"app exited"
        finally:
            signal.alarm(0);vm.terminate();vm.wait()
