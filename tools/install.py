"""Install a flat EL0 program into an offline VeyraOS image, slots 0..9."""
import secrets, argparse, pathlib, struct, zlib, fcntl
p=argparse.ArgumentParser()
p.add_argument('disk',type=pathlib.Path)
p.add_argument('index',type=int,choices=range(10))
p.add_argument('app',type=pathlib.Path)
args=p.parse_args()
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
    f.write(struct.pack('<4sII4xQ',b'VPA1',len(data),zlib.crc32(data),secrets.randbits(63)+1))
