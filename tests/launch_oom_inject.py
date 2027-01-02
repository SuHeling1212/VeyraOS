"""Instrument only the test build. Each hook requests real, impossible RAM."""
from pathlib import Path
import sys
loader = Path(sys.argv[1])
s = loader.read_text()
def add(marker, injection):
    global s
    assert s.count(marker) == 1, marker
    s = s.replace(marker, marker+'\n'+injection)
add('class Jobs {', '''    private launchOOMStage=0
    func failLaunchAt(stage) { this.launchOOMStage=stage }
    private func launchOOM(stage) {
        if this.launchOOMStage==stage {
            this.launchOOMStage=0
            impossible=array.fill(50331648,stage)
            assert(impossible[0]==stage)
        }
    }''')
add('            j=new Process(slot,ctx)', '            this.launchOOM(1)')
add('            registry.adopt(j)', '            this.launchOOM(2)')
add('            assert(screenPolicy.set(registry.root(),j,2))', '            this.launchOOM(3)')
add('        nextThreads=array.append(this.threads,t)', '''        if t.parent==0 { this.launchOOM(4) }
        else { this.launchOOM(5) }''')
add('        if notice==1 { io.println(this.exitMessage) }','        if notice==1 { io.println(native.poolUsed()-native.kernelHeapPages()) }')
loader.write_text(s)
