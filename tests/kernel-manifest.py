"""Verify class coverage even without a VM or a disk image."""
from pathlib import Path
import re
classes=sorted(pair for src in Path("kernel").glob("*.vir")
               for pair in re.findall(r'^class ([\w.]+)(?: extends ([\w.]+))?',src.read_text(),re.M))
manifest=','.join(name+(':'+base if base else '') for name,base in classes)
source=Path('kernel/bootstrap.vir').read_text()
assert re.search(r'func kernelTypes\(\) \{\s*return "([^"]+)"',source)[1]==manifest
assert len(classes)==len(set(name for name,_ in classes))
assert 'schema==dotTypesV8()' in source
print(len(classes),'kernel class descriptors verified')
