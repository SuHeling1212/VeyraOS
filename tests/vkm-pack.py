"""Cross-check the installer and C parser. Payload bytes are never executed."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, "modules")
from install import package

def image(spec, size=16):
    symbols = {"vkm_"+name:i*4 for i,name in enumerate(["init","exit",*spec["exports"]])}
    return package(spec,bytes(size),symbols)

def spec(key, edges=()):
    return dict(id=key,version=1,requires=list(edges),exports=["first","second"])

with tempfile.TemporaryDirectory() as directory:
    root=Path(directory)
    def check(code, *images):
        paths=[]
        for i,data in enumerate(images):
            path=root/str(i)
            path.write_bytes(data)
            paths.append(path)
        r=subprocess.run(["build/vkm-catalog",*paths],capture_output=True,text=True)
        assert r.returncode==code,(r.returncode,code,r.stderr)
        return list(map(int,r.stdout.split()))
    inputs,queue=[image(json.loads(Path("modules",key+".json").read_text()))
                  for key in ["input","queue"]]
    assert check(0,inputs,queue)==[2,1]
    amd=image(json.loads(Path("modules/amdgpu.json").read_text()))
    assert check(0,amd)==[3]
    assert check(0,queue,inputs)==[2,1]
    check(1,inputs[:-1],queue)
    check(2,queue,queue)
    check(3,inputs)
    check(4,image(spec(30,[[2,2]])),queue)
    check(5,image(spec(30,[[31,1]])),image(spec(31,[[30,1]])))
    providers=[image(spec(i)) for i in range(10,18)]
    node=image(spec(40,[[i,1] for i in range(10,18)]),262144)
    assert check(0,node,*providers)==[*range(10,18),40]
    chain=[image(spec(i,[[i+1,1]] if i<162 else [])) for i in range(100,163)]
    assert check(0,*chain)==list(range(162,99,-1))
    check(1,*chain,queue)
    for invalid in [spec(0),spec(3,[[3,1]]),spec(4,[[5,0]]),
                    spec(6,[[7,1],[7,2]]),spec(7,[[i,1] for i in range(10,19)])]:
        try:
            image(invalid)
        except ValueError:
            continue
        raise AssertionError("invalid manifest accepted")
