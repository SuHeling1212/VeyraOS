"""Native Virel semantics after deliberately removing the EL1 interpreter."""
import os, subprocess as sp, tempfile, signal
from pathlib import Path
from fixture import control
signal.signal(signal.SIGALRM,lambda *_: (_ for _ in ()).throw(TimeoutError("native language probe stalled")))
source = """
assert(2 ** 100==1267650600228229401496703205376)
assert(2**3**2==512)
assert(0.1+0.2==0.3)
assert(1.25e2+0x10==141)
assert(not (false and (1/0==0)))
assert(true or (1/0==0))
x=12; y=x**2; assert(y-1==143 and x/3==4)
x=0
while x<10 { x++ }
if x==10 { x=20 } else { x=30 }
assert(x==20 and "你好"+" Virel"=="你好 Virel")
a=[1,2,3]; assert(a[1]+#a==5)
m={"x":5,"y":7}; assert(m["y"]==7 and map.contains(m,"x"))
copy=a; a[1]=9; assert(copy[1]*10+a[1]==29)
m["z"]=11; assert(m["z"]==11)
assert(number("-3/10")==-0.3)
sum=0; for (i=0;i<10;i++) { if i==3 { continue }; if i==7 { break }; sum+=i }; assert(sum==18)
sum=0; for v in [1,2,3] { sum+=v }; assert(sum==6)
func fact(n) { if n<=1 { return 1 }; return n*fact(n-1) }
assert(fact(6)==720 and fact(5)==120)
assert(math.gcd(48,18)==6)
io.println("native semantics passed")
"""
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp); disk=root/"disk"; app=root/"app.bin"; src=root/"probe.vir"
    for slot,code in enumerate([source,'z=1/0; io.println(z)','a=[1,2,3]; io.println(a[8])']):
        src.write_text(code)
        sp.run([os.environ.get("VIRELC","../repo/virelc"),"--target","arm64-el0",src,"-o",app],check=True)
        sp.run(["python3","tools/install.py",disk,str(slot),app],check=True)
    for invalid in ['break','a=[1,"x"]']:
        src.write_text(invalid)
        result=sp.run([os.environ.get("VIRELC","../repo/virelc"),"--target","arm64-el0",src,"-o",app],stdout=sp.PIPE,stderr=sp.STDOUT)
        assert result.returncode!=0,(invalid,result.stdout)
    env=dict(os.environ,VEYRA_DISK=str(disk),VEYRA_CPUS="4")
    with sp.Popen(["./run.sh"],env=env,stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.alarm(90)
            for line in vm.stdout:
                if b"K15 recovery" in line: break
                assert b"panic" not in line,line
            vm.stdin.write(control("0"));vm.stdin.flush()
            line=vm.stdout.readline().strip(); print("native output:",line,flush=True); assert line==b"native semantics passed"
            assert vm.stdout.readline().strip()==b"app exited"
            for slot,expected in [(1,b"Virel trap: integer, division or stack safety violation"),
                                  (2,b"Virel trap: collection bounds or heap capacity violation")]:
                vm.stdin.write(control(str(slot))); vm.stdin.flush()
                actual=vm.stdout.readline().strip()
                print(actual,flush=True)
                assert actual==expected,(actual,expected)
                assert vm.stdout.readline().strip()==(b"app exited" if slot==1 else b"app rejected")
            # Faults in one program do not prevent a later native program running.
            vm.stdin.write(control("0"));vm.stdin.flush()
            assert vm.stdout.readline().strip()==b"native semantics passed"
            assert vm.stdout.readline().strip()==b"app exited"
        finally: signal.alarm(0);vm.terminate()
