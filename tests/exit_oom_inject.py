"""Instrument only the exit test build; request actual excessive RAM once."""
from pathlib import Path
import sys
p=Path(sys.argv[1])
s=p.read_text()
def add(marker,injection):
    global s
    assert s.count(marker)==1,marker
    s=s.replace(marker,marker+'\n'+injection)
add('class Jobs {','''    private exitOOMStage=0
    private func exitOOM(stage) {
        if this.exitOOMStage==stage {
            this.exitOOMStage=0
            io.println(stage)
            impossible=array.fill(50331648,stage)
            assert(impossible[0]==stage)
        }
    }''')
add('    func startBound(slot,registry,screen,expected) {','        this.exitOOMStage=slot+1')
add('            assert(this.tree.unlink(this.registry.root(),job,"t"+string(t.context)))','            if t.parent!=0 { this.exitOOM(1) }')
add('                    t.contextReleased=true','                    this.exitOOM(2)')
add('            j.contextReleased=true','            this.exitOOM(3)')
add('            assert(this.tree.unlink(registry.root(),this.processes,"p"+string(registry.id(j))))','            this.exitOOM(4)')
p.write_text(s)
