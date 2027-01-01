import subprocess as sp,sys,tempfile,pathlib
for kind in ['process','thread']:
 with tempfile.TemporaryDirectory() as tmp:
    p=pathlib.Path(tmp)
    sp.run(['aarch64-linux-gnu-gcc','-Os','-static','-nostdlib','-fno-stack-protector','-D'+kind.upper(),'tests/linux-capacity.c','-o',p/'init'],check=True)
    buf=bytearray()
    for name,mode,data in [('dev',0o40755,b''),('dev/console',0o20600,b''),('init',0o100755,(p/'init').read_bytes()),('TRAILER!!!',0,b'')]:
        buf.extend(b'070701'+b''.join(('%08x'%x).encode() for x in [1,mode,0,0,1,0,len(data),0,0,5,1,len(name)+1,0])+name.encode()+b'\0')
        buf.extend(bytes(-len(buf)%4)+data)
        buf.extend(bytes(-len(buf)%4))
    (p/'rd').write_bytes(buf)
    for ram in [320,512,1024]:
        cmd=['qemu-system-aarch64','-machine','virt,gic-version=3','-cpu','cortex-a57','-m',str(ram),'-smp','1','-nodefaults','-display','none','-serial','stdio','-kernel',sys.argv[1],'-initrd',p/'rd','-append','console=ttyAMA0 quiet panic=1','-no-reboot']
        out=sp.check_output(cmd,timeout=360)
        values=out.split(b"RESULT")[-1].strip().splitlines()
        initial,first,n,remaining,err=map(int,values[:5])
        assert n>100 and err in (11,12),out[-300:]
        print(kind,ram,initial,first,n,remaining,err,int(values[5]) if kind=="process" else None,flush=True)
