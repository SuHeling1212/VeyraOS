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
    assert len(prepare(root,pub,images)) == 8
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
