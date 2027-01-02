"""Construct an explicit self-test entry from the ordinary kernel entry."""
from pathlib import Path
import sys

source=Path("kernel/main.vir").read_text()
for part in Path("tests/selftest").glob("*.vir"):
    if part.stem in ("client","scheduler","data"): continue
    marker=f"// TEST BOOT: {part.stem}\n"
    assert source.count(marker)==1, marker
    source=source.replace(marker,part.read_text())
# The historical registry tests themselves construct these real dependencies.
fallback="out=registry.policy(screen)\ndevices=new Devices()\nserial.reconnect()\nconsole=devices.register(serial,out)\n"
assert source.count(fallback)==1
source=source.replace(fallback,"")
dest=Path(sys.argv[1]);dest.parent.mkdir(parents=True,exist_ok=True)
(dest.parent/"selftest_scheduler.vir").write_text(Path("tests/selftest/scheduler.vir").read_text())
(dest.parent/"selftest_data.vir").write_text(Path("tests/selftest/data.vir").read_text())
dest.write_text(source)
