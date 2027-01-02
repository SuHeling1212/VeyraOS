"""Host parser tests only. No guest execution."""
from panic import validate
import struct
base=0x40080000
probe=struct.pack("<III",0xd2a81c00,0xf9400000,0xd65f03c0)
elf=bytearray(128)
struct.pack_into("<Q",elf,32,64)
struct.pack_into("<IIQQQQ",elf,64,1,5,128,base,base,12)
elf.extend(probe)
values=[0x96000007,base+4,0x40e00000,0x80000000,0x3c5,0x40ffff80,base+8]
def record(fields):
    return b"EL1 panic ESR ELR FAR MPIDR SPSR SP LR"+b"".join(b" %016X"%x for x in fields)
line=record(values)
validate(line,elf,probe)
def reject(data,image=elf):
    try:
        validate(data,image,probe)
    except AssertionError:
        return
    raise AssertionError(data)
for i,bad in enumerate([0x92000007,base+8,0,1,0,0x40ffff81,base+20]):
    fields=values.copy()
    fields[i]=bad
    reject(record(fields))
reject(line[:-1])
reject(line+b" 0")
reject(record(values[:3]))
elf[-5]^=1
reject(line)
print("panic validator passed")
