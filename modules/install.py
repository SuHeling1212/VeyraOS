"""Install a trusted, position-independent .text and its separate export directory."""
import pathlib
import struct
import subprocess
import sys

elf, binary, destination = map(pathlib.Path, sys.argv[1:])
def tool(name, *args):
    return subprocess.check_output(["aarch64-linux-gnu-" + name, *args], text=True)

# Check BEFORE linking so an absolute reference cannot be silently resolved.
for line in tool("readelf", "-Wr", elf.with_suffix(".o")).splitlines():
    if "R_AARCH64_" in line and line.split()[2] not in {"R_AARCH64_CALL26", "R_AARCH64_JUMP26"}:
        raise ValueError(line)
symbols = {}
for line in tool("nm", "-g", elf).splitlines():
    fields = line.split()
    if len(fields)==3 and fields[1]=="T":
        symbols[fields[2]]=int(fields[0],16)
code = binary.read_bytes()
if not 0 < len(code) <= 4096 or len(code)%4:
    raise ValueError("invalid text")
entries = []
for key,name in enumerate(("init","exit","probe","event"),1):
    offset = symbols["vkm_"+name]
    if offset%4 or offset>=len(code):
        raise ValueError(name)
    entries.extend((key,offset))
# ABI 1, EM_AARCH64, input module 1, requires resident virtio-mmio v1.
header=struct.pack("<14Q",0x314d4b56,1,183,1,1,len(code),*entries)
destination.write_bytes(header+code)
