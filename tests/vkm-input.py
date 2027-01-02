"""Inject a keyboard event after the second VirtIO bind, through QMP."""
import json
import os
from pathlib import Path
import signal
import socket
import subprocess
import tempfile
import time

with tempfile.TemporaryDirectory() as tmp:
    log = Path(tmp)/"serial"
    sock = str(Path(tmp)/"qmp")
    with log.open("wb") as stream:
        process = subprocess.Popen(["sh","run.sh"], stdout=stream, stderr=stream,
                                   env=dict(os.environ, VEYRA_QMP=sock), start_new_session=True)
        def wait_for(marker):
            limit = time.monotonic()+35
            while time.monotonic()<limit and process.poll() is None:
                if marker in log.read_bytes():
                    return
                time.sleep(.05)
            raise RuntimeError(marker)
        try:
            wait_for(b"VKM rebound")
            with socket.socket(socket.AF_UNIX) as qmp:
                qmp.settimeout(5)
                qmp.connect(sock)
                f=qmp.makefile("rb")
                assert "QMP" in json.loads(f.readline())
                def command(name, **args):
                    qmp.sendall(json.dumps(dict(execute=name,arguments=args)).encode()+b"\n")
                    while True:
                        reply=json.loads(f.readline())
                        if "error" in reply:
                            raise RuntimeError(reply)
                        if "return" in reply:
                            return
                command("qmp_capabilities")
                command("send-key",keys=[dict(type="qcode",data="a")])
                wait_for(b"VKM key A received")
        finally:
            if process.poll() is None:
                os.killpg(process.pid,signal.SIGTERM)
            process.wait(timeout=5)
            print(log.read_text(errors="replace"))
