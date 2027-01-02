"""Trusted QEMU launcher. Verify private snapshots before exposing any image to EL1."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def prepare(directory, public_key, sources):
    if not 1 <= len(sources) <= 63:
        raise ValueError("expected 1..63 signed modules")
    args = ["-device", f"loader,addr=0x4560f000,data={len(sources)},data-len=8"]
    cursor, code = 16, 0
    for slot, source in enumerate(sources, 1):
        with open(source, "rb") as stream:
            data = stream.read(262401)
        if not 112 < len(data) <= 262400:
            raise ValueError("invalid VKM size")
        snapshot = directory / str(slot)
        snapshot.write_bytes(data)
        signature = Path(str(source) + ".sig")
        subprocess.run(["openssl", "pkeyutl", "-verify", "-rawin", "-pubin",
                        "-inkey", public_key, "-sigfile", signature, "-in", snapshot],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        addr = 0x45600000 + cursor * 4096
        cursor += (len(data)+4095)//4096
        code += (len(data)-112+4095)//4096
        if cursor+code > 512:
            raise ValueError("VKM catalog exceeds shared extent")
        args.extend(["-device", f"loader,addr={0x4560f000+8*slot:#x},data={len(data)},data-len=8",
                     "-device", f"loader,file={snapshot},addr={addr:#x},force-raw=on"])
    return args


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir="build") as directory:
        images = [os.getenv("VEYRA_TRUSTED_INPUT", "build/input.vkm"),
                  os.getenv("VEYRA_TRUSTED_QUEUE", "build/queue.vkm")]
        if "VEYRA_VKM_IMAGES" in os.environ:
            images = os.environ["VEYRA_VKM_IMAGES"].split(os.pathsep)
        try:
            extra = prepare(Path(directory), os.environ["VEYRA_VKM_PUBLIC_KEY"], images)
        except (KeyError, OSError, ValueError, subprocess.CalledProcessError) as error:
            sys.exit(f"VKM authorization failed: {error}")
        sys.exit(subprocess.call(sys.argv[1:] + extra))
