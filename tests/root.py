"""Check class coverage, replica repair and fail-closed root validation."""
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import zlib


def run_boot():
    subprocess.run(['python3', 'tests/boot.py'], env=env, check=True, timeout=35,
                   stdout=subprocess.DEVNULL)


def reject(data):
    disk.write_bytes(data)
    with subprocess.Popen(['./run.sh'], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          env=env) as child:
        try:
            output, _ = child.communicate(b'\x1d0', timeout=2)
        except subprocess.TimeoutExpired:
            child.terminate()
            output, _ = child.communicate(timeout=5)
    assert b'storage unavailable' in output and b'K15 recovery' not in output, output
    assert disk.read_bytes() == data


classes = sorted(pair for src in Path('kernel').glob('*.vir')
                 for pair in re.findall(r'^class ([\w.]+)(?: extends ([\w.]+))?', src.read_text(), re.M))
manifest = ','.join(name + (':' + base if base else '') for name, base in classes).encode()
with tempfile.TemporaryDirectory() as folder:
    disk = Path(folder) / 'root.raw'
    env = dict(os.environ, VEYRA_DISK=str(disk), VEYRA_BOOT_SERIAL_ONLY='1')
    run_boot()
    clean = disk.read_bytes()
    first = clean[8192:12288]
    definition = re.search(rb"class Root extends System \{.*?\n\}",
                           Path("kernel/objects.vir").read_bytes(), re.S)[0]
    assert definition in first
    assert first == clean[12288:16384] and manifest in first
    run_boot()
    assert disk.read_bytes() == clean
    old_manifest = re.search(rb'func preDotTypes\(\) \{\s*return "([^"]+)"', Path('kernel/bootstrap.vir').read_bytes())[1]
    end,=struct.unpack_from('<I',first,8)
    fields=[]
    pos=16
    while pos<end:
        size,=struct.unpack_from('<H',first,pos)
        pos+=2
        fields.append(first[pos:pos+size])
        pos+=size
    assert len(fields)==9 and fields[2]==b'System'
    fields[2]=b'Resource'
    fields[5]=definition.replace(b'extends System',b'extends Resource')
    fields[6]=old_manifest
    payload=b''.join(struct.pack('<H',len(f))+f for f in fields)
    historical=bytearray(4096)
    historical[:16]=first[:16]
    historical[16:16+len(payload)]=payload
    struct.pack_into('<I',historical,8,16+len(payload))
    struct.pack_into('<I',historical,12,zlib.crc32(historical[:12]+payload))
    disk.write_bytes(clean[:8192]+historical+first+clean[16384:])
    run_boot()
    assert disk.read_bytes() == clean
    # A previous dot-root descriptor with a validated shorter class manifest
    # must also migrate without changing any stored root state.
    for schema in [b'dotTypesV3', b'dotTypesV8']:
        prior_dot = re.search(rb'func '+schema+rb'\(\) \{\s*return "([^"]+)"', Path('kernel/bootstrap.vir').read_bytes())[1]
        fields[2]=b'System'
        fields[5]=definition
        fields[6]=prior_dot
        payload=b''.join(struct.pack('<H',len(f))+f for f in fields)
        historical=bytearray(4096)
        historical[:16]=first[:16]
        historical[16:16+len(payload)]=payload
        struct.pack_into('<I',historical,8,16+len(payload))
        struct.pack_into('<I',historical,12,zlib.crc32(historical[:12]+payload))
        disk.write_bytes(clean[:8192]+historical+first+clean[16384:])
        run_boot()
        assert disk.read_bytes()==clean
    for bank in [2, 3]:
        damaged = bytearray(clean)
        damaged[bank * 4096 + 20] ^= 1
        disk.write_bytes(damaged)
        run_boot()
        assert disk.read_bytes() == clean
    damaged[8192 + 20] ^= 1
    reject(damaged)
    # A recomputed CRC must not permit a different type to become root.
    forged = bytearray(first)
    offset = forged.index(b'Root extends System')
    forged[offset:offset + 4] = b'Fake'
    end, = struct.unpack_from('<I', forged, 8)
    struct.pack_into('<I', forged, 12, zlib.crc32(forged[:12] + forged[16:end]))
    reject(clean[:8192] + forged * 2 + clean[16384:])
    print(len(classes), 'classes, clean reboot, replica repair and root rejection OK')
