"""Host-side typed integration-test requests; never installed in VeyraOS.

The test image receives GS + 0xa5 + opcode + u16 byte count + data.
Test descriptions retain their old concise labels to keep each regression
legible, but only the Python test driver interprets those labels.
"""
from pathlib import Path
import struct
import sys

def packet(op, data=b""):
    if isinstance(data, str): data=data.encode()
    if len(data)>1024: raise ValueError("fixture packet too long")
    return b"\x1d\xa5"+bytes([op])+struct.pack("<H",len(data))+data

def query(text):
    if isinstance(text, bytes): text=text.decode()
    parts=text.split()
    key=parts[0]
    if key=="field": return packet(19,parts[1])
    if key=="bytes": return packet(21,":".join(parts[1:]))
    if key=="install": return packet(22,":".join(parts[1:]))
    if key=="run": return packet(23,parts[1])
    if key=="status": return packet(24)
    if key=="gui": return packet(25,parts[1])
    if key in ("keyboard","mouse"): return packet(27,key)
    if key in ("execgrant","execrevoke"):
        return packet(28,":".join(parts[1:]+[str(int(key=="execgrant"))]))
    return packet(18,text)

def control(data):
    if isinstance(data,str): data=data.encode()
    if not data: return b"\x1d" # foreground detach, not a root operation
    if data[0] in b":;": return query(data[1:].rstrip(b"\r\n"))
    if data[0] in b"0123456789" and len(data)==1: return packet(1,bytes([data[0]-48]))
    if data[0]==33 and len(data)==2: return packet(17,data[1:])
    if len(data)<2 or data[1] not in b"0123456789": return packet(255)
    slot=data[1]-48
    base=bytes([slot])
    op={ord(k):v for k,v in zip("sfe xicmudprk".replace(" ",""),[2,3,4,5,6,7,8,9,12,13,14,15])}.get(data[0])
    if op in (4,5,7,8): return packet(op,base+bytes([data[2]-48]))
    if op==6: return packet(op,base+data[2:3])
    if op is not None: return packet(op,base)
    if data[0] in b"nbwz":
        permission,access={ord("n"):(1,0),ord("b"):(0,2),ord("w"):(2,2),ord("z"):(0,0)}[data[0]]
        return packet(10,base+bytes([permission,access]))
    if data[0] in b"tv": return packet(11,base+bytes([int(data[0]==ord("t"))]))
    if data[0] in b"hl": return packet(16,base+bytes([int(data[0]==ord("h"))]))
    return packet(255)

def inject(path):
    src=Path(path).read_text()
    prefix, marker, tail=src.rpartition("while true {")
    if not marker or "jobs.tick(registry,devices,console,screen,Persistent,byte<0)" not in tail:
        raise SystemExit("test fixture requires ordinary scheduler entry")
    loop=Path("tests/fixture.vir").read_text()
    # Retain the independent-refill observation hook from the generated source.
    for line in tail.splitlines():
        if "if not overlapSeen" in line:
            loop=loop.replace("jobs.tick(registry,devices,console,screen,Persistent,fixtureByte<0)","jobs.tick(registry,devices,console,screen,Persistent,fixtureByte<0)\n"+line)
    Path("build/check/main.vir").write_text('import "integer.vir"\n'+prefix+loop)

if __name__=="__main__": inject(sys.argv[1])
