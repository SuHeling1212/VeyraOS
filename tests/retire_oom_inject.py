"""Inject allocation failures in the test-only copy of Registry.retire."""
import sys
from pathlib import Path
p=Path(sys.argv[1])
s=p.read_text()
def add(marker,injection):
    global s
    assert s.count(marker)==1,marker
    s=s.replace(marker,marker+'\n'+injection)
add('class Registry {','''    private retireOOMStage=0
    func failRetireAt(stage) { this.retireOOMStage=stage }
    private func retireOOM(stage) {
        if this.retireOOMStage==stage {
            this.retireOOMStage=0
            impossible=array.fill(50331648,stage)
            assert(impossible[0]==stage)
        }
    }''')
add('            acl.releaseTarget()','            this.retireOOM(1)')
add('                this.policy(target).detach(obj,this.system)','                this.retireOOM(2)')
add('            this.positions=map.remove(this.positions,string(oid))','            this.retireOOM(3)')
add('            obj.changed()','            this.retireOOM(4)')
p.write_text(s)
