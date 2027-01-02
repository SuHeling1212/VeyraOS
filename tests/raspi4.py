"""Firmware FDT -> real Pi4 emulated boot -> actual Virel registry.
This does not execute V3D commands: QEMU raspi4b does not model that GPU.
"""
import os, select, signal, subprocess, sys, time
from pathlib import Path
dtb=Path(sys.argv[1]).resolve()
reject=len(sys.argv)>2 and sys.argv[2]=="reject-arena"
enabled=int(sys.argv[2]) if len(sys.argv)>2 and not reject else 0
subprocess.run(["./tools/build-raspi4.sh"],check=True)
with subprocess.Popen(["./tools/run-raspi4.sh",str(dtb)],stdout=subprocess.PIPE,stderr=subprocess.PIPE) as vm:
    try:
        result=b""
        deadline=time.monotonic()+25
        marker=(b"Pi4 runtime arena unavailable; requires unreserved firmware RAM\r\n" if reject else b"VeyraOS Pi4 early bringup complete; no GPU execution\r\n")
        while time.monotonic()<deadline and marker not in result and vm.poll() is None:
            if select.select([vm.stdout],[],[],.25)[0]:
                result+=os.read(vm.stdout.fileno(),4096)
        expected=[b"VeyraOS BCM2711 EL1 early boot",
                  b"VeyraOS Registry and ACL verified",
                  b"V3D candidate generation 42",
                  b"V3D hub 4273995776",b"V3D core 4274012160",
                  f"V3D firmware enabled {enabled}".encode(),
                  marker.strip()]
        if reject: expected=[marker.strip()]
        print(result.decode(errors="replace"),flush=True)
        assert result.splitlines()==expected,result
    finally:
        vm.terminate();vm.wait(timeout=5)
        print(vm.stderr.read().decode(errors="replace"))
