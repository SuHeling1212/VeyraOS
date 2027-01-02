import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, "modules")
from launch import prepare

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    key, pub = root/"key", root/"pub"
    subprocess.run(["openssl","genpkey","-algorithm","ED25519","-out",key],check=True)
    subprocess.run(["openssl","pkey","-in",key,"-pubout","-out",pub],check=True)
    images = [root/"input",root/"queue"]
    for i, image in enumerate(images):
        image.write_bytes(bytes([i])*116)
    subprocess.run(["sh","modules/sign.sh",*images],check=True,
                   env=dict(os.environ,VEYRA_VKM_PRIVATE_KEY=str(key)))
    loaded = prepare(root,pub,images)
    assert len(loaded)==10 and "0x4560f000,data=2" in loaded[1]
    assert "addr=0x45610000" in loaded[5] and "addr=0x45616000" in loaded[9]
    for invalid in ([],images*17):
        try:
            prepare(root,pub,invalid)
        except ValueError:
            continue
        raise AssertionError("invalid catalog length")
    images[1].write_bytes(bytes(116))
    assert (root/"2").read_bytes() == bytes([1])*116
    for missing in (False,True):
        if missing:
            images[1].unlink()
        try:
            prepare(root,pub,images)
        except (subprocess.CalledProcessError, FileNotFoundError):
            continue
        raise AssertionError("unauthorized provider")
