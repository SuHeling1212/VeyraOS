"""Install a flat EL0 program into an offline VeyraOS image, slots 0..65535."""
import secrets, argparse, pathlib, struct, zlib, fcntl
p=argparse.ArgumentParser()
p.add_argument('disk',type=pathlib.Path)
p.add_argument('index',type=int)
p.add_argument('app',type=pathlib.Path)
p.add_argument('--show-id',action='store_true',help='Print the installation ID for named launches')
args=p.parse_args()
if not 0 <= args.index <= 65535: p.error("slot must be 0..65535")
data=args.app.read_bytes()
if not 0<len(data)<=2**21 or len(data)%4:
    p.error("expected aligned application up to 2 MiB")
with args.disk.open('r+b' if args.disk.exists() else 'x+b') as f:
    fcntl.lockf(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
    base=4096*(128+args.index*513)
    f.seek(base)
    f.write(bytes(4096))
    f.write(data)
    f.write(bytes((-len(data))%4096))
    f.seek(base)
    installation=secrets.randbits(63)+1
    f.write(struct.pack('<4sII4xQ',b'VPA1',len(data),zlib.crc32(data),installation))
if args.show_id: print(installation)
