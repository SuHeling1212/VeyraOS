"""Package a signed-by-operator, position-independent AAPCS64 text image."""
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def positive(value):
    if type(value) is not int or not 1 <= value <= 0xffffffff:
        raise ValueError("expected nonzero u32")
    return value


def package(spec, code, symbols):
    if not 0 < len(code) <= 262144 or len(code) % 4:
        raise ValueError("invalid text length")
    if set(spec) != {"id", "version", "requires", "exports"}:
        raise ValueError("invalid manifest fields")
    module, version = positive(spec["id"]), positive(spec["version"])
    dependencies, exports = spec["requires"], spec["exports"]
    if not isinstance(dependencies, list) or len(dependencies) > 8:
        raise ValueError("invalid dependency list")
    if not isinstance(exports, list) or len(exports) != 2 or len(set(exports)) != 2:
        raise ValueError("expected two distinct service exports")
    if module == 1 and (exports != ["probe", "event"] or len(dependencies) != 1 or dependencies[0][0]!=2):
        raise ValueError("input requires virtqueue")
    if module == 2 and (exports != ["bind", "post"] or dependencies):
        raise ValueError("invalid virtqueue contract")
    if module == 3 and (exports != ["probe", "bar"] or dependencies):
        raise ValueError("invalid AMD PCI probe contract")
    need = []
    ids = {module}
    for provider, minimum in dependencies:
        if positive(provider) in ids:
            raise ValueError("duplicate or self dependency")
        ids.add(provider)
        need.extend((provider, positive(minimum)))
    entries = []
    for key, name in enumerate(("init", "exit", *exports), 1):
        offset = symbols["vkm_" + name]
        if offset % 4 or not 0 <= offset < len(code):
            raise ValueError(name)
        entries.extend((key, offset))
    fields = [0x314d4b56, 3, 183, module, version, len(code),
              *entries, len(dependencies), 0, *need]
    return struct.pack("<32Q", *fields, *([0]*(32-len(fields)))) + code


def tool(name, *args):
    return subprocess.check_output(["aarch64-linux-gnu-" + name, *args], text=True)


def install(elf, manifest, destination):
    # Only PC-relative branches may be fixed up by the static linker.
    obj = elf.with_suffix(".o")
    for path, kind in ((obj, 1), (elf, 2)):
        header = path.read_bytes()[:20]
        if header[:7] != b"\x7fELF\x02\x01\x01" or header[16:20] != struct.pack("<HH", kind, 183):
            raise ValueError("expected AArch64 ELF")
    for line in tool("readelf", "-Wr", obj).splitlines():
        if "R_AARCH64_" in line and line.split()[2] not in {"R_AARCH64_CALL26", "R_AARCH64_JUMP26"}:
            raise ValueError(line)
    symbols = {}
    for line in tool("nm", "-g", elf).splitlines():
        fields = line.split()
        if len(fields)==3 and fields[1]=="T":
            symbols[fields[2]]=int(fields[0],16)
    with tempfile.TemporaryDirectory() as work:
        raw = Path(work)/"text.bin"
        subprocess.run(["aarch64-linux-gnu-objcopy", "-j", ".text", "-O", "binary",
                        elf, raw], check=True)
        code = raw.read_bytes()
    destination.write_bytes(package(json.loads(manifest.read_text()),code,symbols))


if __name__ == "__main__":
    install(*map(Path, sys.argv[1:]))
