"""Build a one-operation maintenance image. Never deploy as the normal kernel."""
import os, re, struct, sys
from pathlib import Path

op,label,*args=os.environ["VEYRA_CATALOG"].split(":")
if not re.fullmatch("[a-zA-Z0-9_-]{1,64}",label) or label.startswith("launch"):
    sys.exit("invalid application name")
if op=="install" and len(args)==1 and re.fullmatch("[0-9]{1,5}",args[0]):
    slot=int(args[0])
    if slot>65535: sys.exit("invalid slot")
    with open(os.environ.get("VEYRA_DISK","build/objects.raw"),"rb") as disk:
        disk.seek(4096*(128+slot*513))
        magic,size,crc,identity=struct.unpack("<4sII4xQ",disk.read(24))
        if magic!=b"VPA1" or not 0<identity<=2**63: sys.exit("invalid installation")
    expression=f'jobs.installName(root,"{label}",{slot},{identity})>0'
elif op=="remove" and not args:
    expression=f'jobs.uninstallName(root,"{label}")'
else:
    sys.exit("expected install:name:slot or remove:name")
source=Path(sys.argv[1]).read_text()
before,marker,after=source.partition("// Offline boot policy.")
if not marker: sys.exit("boot policy missing")
Path("build/check/main.vir").write_text(before+f'''
if storageReady and {expression} {{ io.println("catalog committed") }}
else {{ io.println("catalog rejected") }}
while true {{ }}
''')
