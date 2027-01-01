import os,subprocess as sp,signal
for ram in (320,512,1024):
    sp.run(['./build.sh'],env=dict(os.environ,VEYRA_EL1_HEAP="0",VEYRA_RAM_MIB=str(ram),VEYRA_PRESSURE='1'),check=True)
    with sp.Popen(['./run.sh'],stdin=sp.PIPE,stdout=sp.PIPE) as vm:
        try:
            signal.signal(signal.SIGALRM,lambda *_: (_ for _ in ()).throw(TimeoutError()))
            signal.alarm(480)
            for line in vm.stdout:
                print(ram,line.strip(),flush=True)
                if b'K2 page' in line: break
            base=int(vm.stdout.readline())
            for kind in ('process','thread'):
                n,peak=divmod(int(vm.stdout.readline()),1000000)
                end=int(vm.stdout.readline())
                print(ram,kind,n,base,peak,end,flush=True)
                assert base==end and n>0 and peak>base and ram*256-peak<512
            assert b'K3 object' in vm.stdout.readline()
        finally:
            vm.terminate()
            signal.alarm(0)
