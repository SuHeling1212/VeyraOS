"""Offline named application deployment and explicit pinned startup policy.

Run only on a stopped object disk. The normal kernel is unchanged; it mounts
the same catalog format used by its runtime installer. Never overwrite an
occupied installation. The old binary remains until an explicit future GC.
"""
import argparse, fcntl, json, os, pathlib, secrets, struct, zlib

BLOCK=4096; BANK=30*BLOCK; BASE=128*BLOCK; SLOT=513*BLOCK; MAX=65535
MAGIC=0x31525956

def valid_name(name):
    return 0<len(name)<=64 and not name.startswith("launch") and "." not in name and " " not in name and not any(x<32 or x==127 for x in name.encode())

def read_at(f,offset,size):
    f.seek(offset); return f.read(size)

def write_at(f,offset,data):
    f.seek(offset); f.write(data)

def sync(f):
    f.flush();os.fsync(f.fileno())

def read_catalog(f):
    valid=[]; nonblank=False
    for bank in range(2):
        offset=(4+bank*30)*BLOCK
        raw=read_at(f,offset,BANK)
        nonblank |= any(raw[:BLOCK])
        if len(raw)<BLOCK: continue
        magic,gen,end,crc=struct.unpack_from("<4I",raw)
        if magic!=MAGIC or not gen or gen%2!=bank or not 16<=end<=len(raw) or zlib.crc32(raw[:12]+raw[16:end])!=crc: continue
        valid.append((gen,raw[16:end]))
    if not valid:
        if nonblank: raise ValueError("both catalog banks invalid; refusing overwrite")
        return 0,{},None
    gen,data=max(valid)
    pos=0
    def get():
        nonlocal pos
        if pos+2>len(data): raise ValueError("truncated catalog field")
        n=struct.unpack_from("<H",data,pos)[0];pos+=2
        if pos+n>len(data): raise ValueError("truncated catalog value")
        result=data[pos:pos+n].decode("utf-8");pos+=n
        return result
    def pin():
        name,slot,ident=get(),int(get()),int(get())
        if not valid_name(name) or not 0<=slot<=MAX or not 0<ident<2**64: raise ValueError("invalid catalog pin")
        return name,slot,ident
    version=get()
    if version not in ("VeyraCatalog1","VeyraCatalog2"): raise ValueError("unsupported catalog format")
    count=int(get())
    if not 0<=count<=len(data)//8: raise ValueError("invalid catalog count")
    entries={}
    for _ in range(count):
        name,slot,ident=pin()
        if name in entries: raise ValueError("duplicate definition")
        entries[name]=(slot,ident)
    policy=None
    if version=="VeyraCatalog2":
        name,slot,ident=pin();flags=int(get());n=int(get())
        if not 0<=flags<=15 or not 0<=n<=64: raise ValueError("invalid boot policy")
        grants=[pin() for _ in range(n)]
        if len({g[0] for g in grants})!=n: raise ValueError("duplicate grant")
        policy=(name,slot,ident,flags,grants)
    if pos!=len(data): raise ValueError("catalog trailer")
    return gen,entries,policy

def write_catalog(f,gen,entries,policy):
    fields=["VeyraCatalog2" if policy else "VeyraCatalog1",str(len(entries))]
    for name,(slot,ident) in entries.items(): fields += [name,str(slot),str(ident)]
    if policy:
        name,slot,ident,flags,grants=policy
        fields += [name,str(slot),str(ident),str(flags),str(len(grants))]
        for name,slot,ident in grants: fields += [name,str(slot),str(ident)]
    payload=bytearray()
    for field in fields:
        b=field.encode("utf-8");payload+=struct.pack("<H",len(b))+b
    end=16+len(payload)
    if end>BANK or gen>=2**32-1: raise ValueError("catalog full")
    gen+=1
    first=struct.pack("<3I",MAGIC,gen,end)
    raw=first+struct.pack("<I",zlib.crc32(first+payload))+payload
    raw+=bytes((-len(raw))%BLOCK)
    offset=(4+gen%2*30)*BLOCK
    write_at(f,offset+BLOCK,raw[BLOCK:]);sync(f)
    write_at(f,offset,raw[:BLOCK]);sync(f)

def check_image(f,slot,ident):
    off=BASE+slot*SLOT
    h=read_at(f,off,24)
    if len(h)!=24: return False
    magic,size,crc,found=struct.unpack("<4sII4xQ",h)
    if magic!=b"VPA1" or found!=ident or not 0<size<=2**21 or size%4: return False
    data=read_at(f,off+BLOCK,size)
    return len(data)==size and zlib.crc32(data)==crc

def install(f,entries,label,data,replace,reserve):
    if not valid_name(label) or not 0<len(data)<=2**21 or len(data)%4: raise ValueError("invalid name or machine code")
    if (label in entries)!=replace: raise ValueError("use --replace only for an existing application")
    occupied={slot for slot,_ in entries.values()}
    for slot in range(MAX+1):
        if slot in occupied or any(read_at(f,BASE+slot*SLOT,BLOCK)): continue
        break
    else: raise ValueError("no vacant installation slots")
    newsize=BASE+(min(MAX+1,slot+1+reserve))*SLOT
    if os.fstat(f.fileno()).st_size<newsize: f.truncate(newsize)
    off=BASE+slot*SLOT
    write_at(f,off+BLOCK,data+bytes((-len(data))%BLOCK));sync(f)
    ident=secrets.randbits(63)+1
    write_at(f,off,struct.pack("<4sII4xQ",b"VPA1",len(data),zlib.crc32(data),ident)+bytes(BLOCK-24));sync(f)
    entries[label]=(slot,ident)

p=argparse.ArgumentParser(description=__doc__)
p.add_argument("disk",type=pathlib.Path)
sub=p.add_subparsers(dest="action",required=True)
install_p=sub.add_parser("install")
install_p.add_argument("name");install_p.add_argument("image",type=pathlib.Path)
install_p.add_argument("--replace",action="store_true");install_p.add_argument("--reserve",type=int,default=4)
boot=sub.add_parser("boot")
boot.add_argument("name")
for flag in ("foreground","graphics","catalog","inspect"): boot.add_argument("--"+flag,action="store_true")
boot.add_argument("--grant",action="append",default=[])
sub.add_parser("clear-boot");sub.add_parser("list")
args=p.parse_args()
try:
    exists=args.disk.exists()
    if not exists and args.action!="install": raise ValueError("object disk does not exist")
    with args.disk.open("r+b" if exists else "x+b") as f:
        fcntl.lockf(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
        size=os.fstat(f.fileno()).st_size
        if size and size<BASE: raise ValueError("incomplete object disk")
        if not size: f.truncate(BASE)
        gen,entries,policy=read_catalog(f)
        if args.action=="install":
            if not 0<=args.reserve<=256: raise ValueError("reserve must be 0..256")
            install(f,entries,args.name,args.image.read_bytes(),args.replace,args.reserve)
            write_catalog(f,gen,entries,policy)
            print("installed",args.name)
        elif args.action=="boot":
            if args.name not in entries or len(args.grant)>64 or len(set(args.grant))!=len(args.grant): raise ValueError("unknown boot application or invalid grants")
            names=[args.name]+args.grant
            if any(name not in entries or not check_image(f,*entries[name]) for name in names): raise ValueError("missing or damaged pinned installation")
            flags=sum((1<<i) for i,flag in enumerate(("foreground","graphics","catalog","inspect")) if getattr(args,flag))
            policy=(args.name,*entries[args.name],flags,[(name,*entries[name]) for name in args.grant])
            write_catalog(f,gen,entries,policy)
            print("boot policy pinned",args.name)
        elif args.action=="clear-boot":
            write_catalog(f,gen,entries,None);print("boot policy cleared")
        else:
            print(json.dumps({"applications":list(entries),"boot":policy[0] if policy else None,
                              "boot_valid":bool(policy and entries.get(policy[0])==(policy[1],policy[2]))},
                             ensure_ascii=False))
except (OSError,ValueError,struct.error) as e:
    p.error(str(e))
