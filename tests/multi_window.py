"""Three native named EL0 clients; window policy is in user mode.

CPU mode requires no GL. Venus mode renders a real shader into the delegated
client Surface. Actual QMP input and scanout are verified where supported.
"""
import json, os, shutil, signal, struct, subprocess as sp, tempfile, time
from pathlib import Path
venus=os.getenv("VEYRA_MULTI_VENUS","0")=="1"
signal.signal(signal.SIGALRM,lambda *_: (_ for _ in ()).throw(TimeoutError("multi-window stalled")))
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);disk=root/"disk";src=root/"app.vir";app=root/"app.bin";serial=root/"serial"
    for f in Path("sdk").glob("*.vir"): shutil.copy(f,root)
    env={k:v for k,v in os.environ.items() if not k.startswith("VEYRA_TEST_") and not k.startswith("VEYRA_INIT_")}
    env.pop("VEYRA_CATALOG",None)
    env.update(VEYRA_DISK=str(disk),VEYRA_CPUS="4",VEYRA_DEVICES="1",VEYRA_VENUS=str(int(venus)),
               VEYRA_SERIAL_LOG=str(serial),VEYRA_DISPLAY="sdl,gl=on" if venus else "none")
    def deploy(label,code):
        src.write_text(code)
        sp.run([env.get("VIRELC","../repo/virelc"),"--target","arm64-el0",src,"-o",app],check=True)
        sp.run(["python3","tools/deploy.py",disk,"install",label,app],check=True)
    red='''
import "graphics.vir"
s=new graphics.Surface(8,8)
id=s.id()
s.fill(255)
assert(not s.resize(1921,2))
assert(s.getPixel(0,0)==255)
assert(s.resize(40,32) and s.id()==id and s.getPixel(0,0)==0)
s.fill(16711680)
while s.manager()==0 { CPU.invoke(1001) }
assert(s.share(s.manager()))
assert(not s.present())
clicked=false
while true {
    mouse=s.routedMouse()
    if graphics.eventType(mouse)==1 and graphics.eventCode(mouse)==272 and graphics.eventValue(mouse)==1 { clicked=true }
    key=s.routedKeyboard()
    if key!=0 {
        assert(graphics.eventCode(key)==30 and clicked)
        io.println("red input verified")
        break
    }
    CPU.invoke(1001)
}
assert(s.close())
'''
    green='''
import "graphics.vir"
import "vulkan.vir"
s=new graphics.Surface(64,64)
s.fill(255)
while s.manager()==0 { CPU.invoke(1001) }
assert(not vulkan.available())
assert(s.share(s.manager()))
RENDER
assert(s.getPixel(32,32)==65280 and s.getPixel(0,0)==0 and s.getPixel(63,63)==0)
assert(not s.present())
while true {
    key=s.routedKeyboard()
    if key!=0 {
        assert(graphics.eventCode(key)==48)
        io.println("green input verified")
        assert(s.resize(1920,1080))
        s.pixel(0,0,1193046)
        while true { CPU.invoke(1001) }
    }
    CPU.invoke(1001)
}
// Manager deliberately terminates the process with its Surface still live.
'''
    if venus:
        words=[]
        for stage in ("vert","frag"):
            shader=root/(stage+".spv")
            sp.run([os.environ.get("GLSLANG","glslangValidator"),"-V",f"tests/shaders/triangle.{stage}","-o",shader],check=True)
            raw=shader.read_bytes();words.append(list(struct.unpack("<"+"I"*(len(raw)//4),raw)))
        render='''while not vulkan.available() { CPU.invoke(1001) }
ctx=new vulkan.Context()
assert(ctx.createDevice())
assert(ctx.renderInto(s,VERT,FRAG,0,0,64,64))
// Deliberately leave VkDevice/instance live until forced process teardown.
io.println("delegated Vulkan Surface verified")'''.replace("VERT",str(words[0])).replace("FRAG",str(words[1]))
    else:
        render='s.fill(0)\ns.rect(20,20,24,24,65280)'
    green=green.replace("RENDER",render)
    manager='''
import "graphics.vir"
import "windows.vir"
import "vulkan.vir"
import "applications.vir"
screen=graphics.fullScreen()
assert(screen.width()==1920 and screen.height()==1080)
sid=screen.id()
assert(screen.resize(128,112) and screen.resize(1920,1080) and screen.id()==sid)
assert(not screen.resize(1920,1081))
start=CPU.invoke(8)
for (n=0;n<5;n++) {
    screen.fill(1122867+n)
    assert(screen.present())
}
io.println("five full frames ms "+string(CPU.invoke(8)-start))
wm=new windows.Manager(screen)
a=applications.launchNamed("red")
b=applications.launchNamed("green")
assert(a>0 and b>0 and a!=b)
while true {
    assert(wm.sync())
    if wm.count()==2 { break }
    CPU.invoke(1001)
}
red=0;green=0
for i in [0,1] {
    id=wm.windowId(i)
    size=screen.clientSize(id)
    if size==40*65536+32 { red=id }
    else if size==64*65536+64 { green=id }
}
assert(red>0 and green>0 and red!=green)
assert(wm.place(red,5,5) and wm.place(green,20,20))
assert(wm.bringFront(green))
assert(wm.hit(22,22)==green and wm.hit(10,10)==red and wm.hit(100,100)==0)
GRANT
ready=false
for (i=0;i<2000;i++) {
    if wm.draw(1122867) and screen.getPixel(52,52)==65280 and screen.getPixel(22,22)==0 {
        ready=true;break
    }
    CPU.invoke(1001)
}
assert(ready)
assert(wm.bringFront(red) and wm.draw(1122867))
assert(wm.hit(22,22)==red and screen.getPixel(22,22)==16711680)
assert(wm.place(red,-5,-5) and wm.draw(1122867))
assert(screen.getPixel(0,0)==16711680)
assert(wm.place(red,5,5) and wm.bringFront(green) and wm.draw(1122867))
screen.rect(-12,-12,16,16,16776960)
screen.rect(1916,1076,16,16,65535)
screen.pixel(1919,0,16711935)
screen.pixel(0,1079,16777215)
screen.line(900,540,1020,540,16711680)
screen.bitmap(1022,512,4,1,[1,2,3,4])
screen.bitmap(1918,539,2,2,[255,65280,16711680,0])
screen.pixel(0,540,1193046)
assert(screen.getPixel(1919,539)==65280 and screen.getPixel(0,540)==1193046)
assert(screen.present())
io.println("multi-window frame ready")
while wm.focus()!=red { wm.pollInput();CPU.invoke(1001) }
io.println("red focus ready")
while applications.status(a)!=0 { wm.pollInput();CPU.invoke(1001) }
assert(wm.sync() and wm.count()==1)
assert(wm.focus()==0 and wm.activate(green) and wm.draw(1122867))
io.println("green focus ready")
while true {
    wm.pollInput()
    if screen.blit(green,110,100,0,0,1,1) and screen.getPixel(110,100)==1193046 { break }
    CPU.invoke(1001)
}
assert(applications.stop(b))
while applications.status(b)!=0 { CPU.invoke(1001) }
RECLAIM
assert(wm.sync() and wm.count()==0 and wm.focus()==0)
assert(screen.close())
io.println("multi-window cleanup complete")
'''.replace("GRANT",'assert(vulkan.available() and vulkan.delegate(green) and not vulkan.available())' if venus else 'assert(not vulkan.available())').replace("RECLAIM", 'assert(vulkan.available()); fresh=new vulkan.Context(); assert(fresh.createDevice() and fresh.close());io.println("Vulkan lease reclaimed after termination")' if venus else '')
    deploy("red",red);deploy("green",green);deploy("manager",manager)
    sp.run(["python3","tools/deploy.py",disk,"boot","manager","--graphics","--grant","red","--grant","green"],check=True)
    sp.run(["./build.sh"],env=env,check=True)
    with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(120)
            def wait(marker):
                at=time.monotonic()
                while vm.poll() is None and time.monotonic()-at<90:
                    data=serial.read_bytes() if serial.exists() else b""
                    assert not any(x in data for x in [b"panic",b"trap",b"uncaught",b"init unavailable"]),data
                    if marker in data: return data
                    time.sleep(.05)
                raise AssertionError((marker,data))
            assert 'QMP' in json.loads(vm.stdout.readline())
            def qmp(name,**args):
                vm.stdin.write(json.dumps(dict(execute=name,arguments=args)).encode()+b"\n");vm.stdin.flush()
                while True:
                    result=json.loads(vm.stdout.readline())
                    if "event" not in result: return result
            def send(events):
                result=qmp("input-send-event",events=events);assert "return" in result,result
            assert "return" in qmp("qmp_capabilities")
            data=wait(b"multi-window frame ready")
            if venus: assert b"delegated Vulkan Surface verified" in data
            pic=root/"frame.ppm"
            result=qmp("screendump",filename=str(pic))
            if "return" in result:
                raw=pic.read_bytes()
                assert bytes.fromhex("ff0000")*8 in raw and bytes.fromhex("00ff00")*8 in raw, result
                header=b"P6\n1920 1080\n255\n"
                assert raw.startswith(header) and len(raw)==len(header)+1920*1080*3
                def check(x,y,c):
                    pos=len(header)+3*(y*1920+x)
                    assert raw[pos:pos+3]==c.to_bytes(3,"big"),(x,y,raw[pos:pos+3],c)
                for pos in [(0,0,0xffff00),(3,3,0xffff00),(4,3,0x112233),
                            (1919,0,0xff00ff),(0,1079,0xffffff),(1919,1079,0xffff),
                            (1915,1079,0x112233),(960,540,0xff0000),(1918,539,255),
                            (1919,539,65280),(0,540,0x123456),(1918,540,0xff0000),
                            (1919,540,0),(10,10,0xff0000),(52,52,0xff00)]:
                    check(*pos)
                for i in range(4): check(1022+i,512,i+1)
                Path("build/fullhd.ppm").write_bytes(raw)
                print("Real scanout screenshot",len(raw),"bytes")
            else:
                assert venus and "surface" in str(result).lower(),result
                print("Venus GL frontend exposes no QMP surface; actual present and composed pixels verified",result)
            send([dict(type="rel",data=dict(axis="x",value=10)),dict(type="rel",data=dict(axis="y",value=10)),
                  dict(type="btn",data=dict(button="left",down=True))])
            wait(b"red focus ready")
            send([dict(type="key",data=dict(down=True,key=dict(type="qcode",data="a")))])
            wait(b"green focus ready")
            send([dict(type="key",data=dict(down=True,key=dict(type="qcode",data="b")))])
            data=wait(b"multi-window cleanup complete\r\napp exited")
            assert b"red input verified" in data and b"green input verified" in data
            if venus: assert b"Vulkan lease reclaimed after termination" in data
            print(data.decode(errors="replace"))
        finally:
            signal.alarm(0);vm.terminate();vm.wait()
