"""Bind an optional EL0 boot job to one trusted offline installation."""
import os
import json
from pathlib import Path
import struct
import sys

focus = os.environ.get("VEYRA_INIT_FOREGROUND", "0")
if focus not in ("0", "1"):
    sys.exit("expected VEYRA_INIT_FOREGROUND=0 or 1")
graphics=os.environ.get("VEYRA_INIT_GRAPHICS","0")
if graphics not in ("0","1"): sys.exit("expected VEYRA_INIT_GRAPHICS=0 or 1")
named=os.environ.get("VEYRA_INIT_NAMED_GRANTS","")
labels=named.split(",") if named else []
if len(set(labels))!=len(labels) or any(not label or len(label)>64 or "." in label or " " in label or label.startswith("launch") or any(ord(ch)<32 or ord(ch)==127 for ch in label) for label in labels):
    sys.exit("invalid or duplicate named application grant")
slot = os.environ.get("VEYRA_INIT_SLOT", "")
grants = os.environ.get("VEYRA_INIT_GRANTS", "")
# Preserve legacy digit lists. A comma selects decimal slot numbers.
targets = grants.strip(",").split(",") if "," in grants else list(grants)
for value in [slot, *targets]:
    if not value.isascii() or not value.isdecimal() or len(value)>5 or str(int(value))!=value or int(value)>65535:
        sys.exit("invalid installation slot")
if len(set(targets)) != len(targets) or slot in targets:
    sys.exit("expected distinct launch targets other than init")
grants = ",".join(targets)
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
                   "initialCatalogAdmin": "true" if os.getenv("VEYRA_INIT_CATALOG_ADMIN")=="1" else "false",
                   "initialInspector": "true" if os.getenv("VEYRA_INIT_INSPECTOR")=="1" else "false",
                   "initialGraphics": "true" if graphics == "1" else "false",
                   "initialNamedGrants": json.dumps(named,ensure_ascii=False),
                   "initialSlot": slot, "initialInstallation": str(identity),
                   "initialGrants": '"' + grants + '"'}.items():
    lines = source.splitlines(keepends=True)
    i, = (i for i, line in enumerate(lines) if line.startswith(key + "="))
    lines[i] = key + "=" + value + "\n"
    source = "".join(lines)
Path("build/check/main.vir").write_text(source)
