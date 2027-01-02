"""Trusted QEMU launcher. Verify private snapshots before exposing either to EL1."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def prepare(directory, public_key, sources):
    args = []
    for slot, source in enumerate(sources, 1):
        with open(source, "rb") as stream:
            data = stream.read(4209)
        if not 112 < len(data) <= 4208:
            raise ValueError("invalid VKM size")
        snapshot = directory / str(slot)
        snapshot.write_bytes(data)
        signature = Path(str(source) + ".sig")
        subprocess.run(["openssl", "pkeyutl", "-verify", "-rawin", "-pubin",
                        "-inkey", public_key, "-sigfile", signature, "-in", snapshot],
                       check=True, stdout=subprocess.DEVNULL)
        addr = 0x45600000 + slot * 65536
        args.extend(["-device", f"loader,addr={addr-8:#x},data={len(data)},data-len=8",
                     "-device", f"loader,file={snapshot},addr={addr:#x},force-raw=on"])
    return args


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir="build") as directory:
        images = [os.getenv("VEYRA_TRUSTED_INPUT", "build/input.vkm"),
                  os.getenv("VEYRA_TRUSTED_QUEUE", "build/queue.vkm")]
        try:
            extra = prepare(Path(directory), os.environ["VEYRA_VKM_PUBLIC_KEY"], images)
        except (KeyError, OSError, ValueError, subprocess.CalledProcessError) as error:
            sys.exit(f"VKM authorization failed: {error}")
        sys.exit(subprocess.call(sys.argv[1:] + extra))
