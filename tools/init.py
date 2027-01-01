"""Bind an optional EL0 boot job to one trusted offline installation."""
import os
from pathlib import Path
import struct
import sys

focus = os.environ.get("VEYRA_INIT_FOREGROUND", "0")
if focus not in ("0", "1"):
    sys.exit("expected VEYRA_INIT_FOREGROUND=0 or 1")
slot = os.environ.get("VEYRA_INIT_SLOT", "")
grants = os.environ.get("VEYRA_INIT_GRANTS", "")
if len(slot) != 1 or any(c not in "0123456789" for c in slot + grants):
    sys.exit("expected one init slot and optional launch slot digits")
if len(set(grants)) != len(grants) or slot in grants:
    sys.exit("expected distinct launch targets other than init")
with open(os.environ.get("VEYRA_DISK", "build/objects.raw"), "rb") as disk:
    disk.seek(4096 * (128 + 513 * int(slot)))
    header = disk.read(24)
if len(header) != 24 or header[:4] != b"VPA1":
    sys.exit("init slot is empty or invalid")
identity = struct.unpack_from("<Q", header, 16)[0]
if not 0 < identity <= 2**63:
    sys.exit("invalid installation ID")
source = Path(sys.argv[1]).read_text()
for key, value in {"initialFocus": "true" if focus == "1" else "false",
                   "initialSlot": slot, "initialInstallation": str(identity),
                   "initialGrants": '"' + grants + '"'}.items():
    lines = source.splitlines(keepends=True)
    i, = (i for i, line in enumerate(lines) if line.startswith(key + "="))
    lines[i] = key + "=" + value + "\n"
    source = "".join(lines)
Path("build/check/main.vir").write_text(source)
