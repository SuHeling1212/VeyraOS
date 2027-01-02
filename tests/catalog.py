"""Durable named application definitions, previous-bank recovery, fail closed."""
from fixture import control, packet, query as query_request
import os, signal, struct, subprocess as sp, tempfile, zlib
from pathlib import Path

def timeout(*_):
    raise TimeoutError('application catalog test stalled')
signal.signal(signal.SIGALRM,timeout)
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'disk.raw'
    src=disk.with_suffix('.vir')
    app=disk.with_suffix('.bin')
    src.write_text('io.println(42)')
    sp.run([os.environ.get('VIRELC','../repo/virelc'),'--target','arm64-el0',src,'-o',app],check=True)
    installation=int(sp.check_output(['python3','tools/install.py',disk,'0',app,'--show-id']))
    env=dict(os.environ,VEYRA_DISK=str(disk))
    def catalog_bytes():
        return disk.read_bytes()[4*4096:64*4096]
    def bank_generations():
        raw=catalog_bytes()
        result=[]
        for bank in range(2):
            data=raw[bank*30*4096:(bank+1)*30*4096]
            magic,gen,end,crc=struct.unpack_from('<4I',data)
            if magic==0x31525956 and 16<=end<=len(data) and zlib.crc32(data[:12]+data[16:end])==crc:
                result.append((gen,bank))
        return result
    def boot():
        vm=sp.Popen(['./run.sh'],env=env,stdin=sp.PIPE,stdout=sp.PIPE)
        signal.alarm(45)
        for line in vm.stdout:
            assert b'panic' not in line and b'trap' not in line,line
            if b'K15 recovery' in line: return vm
        vm.terminate()
        raise AssertionError('boot failed')
    def close(vm):
        signal.alarm(0)
        vm.terminate(); vm.wait(timeout=5)
    def command(vm,line):
        vm.stdin.write(query_request(line))
        vm.stdin.flush()
        value=vm.stdout.readline().strip()
        print(line,value,flush=True)
        return value
    def run(vm,name):
        assert int(command(vm,'run '+name))>0
        assert vm.stdout.readline().strip()==b'42'
        assert vm.stdout.readline().strip()==b'app exited'
        assert command(vm,'status')==b'1'
    vm=boot()
    try:
        assert int(command(vm,f'install alpha 0 {installation}'))>0
        assert int(command(vm,f'install beta 0 {installation}'))>0
        saved=catalog_bytes()
        assert command(vm,f'install alpha 0 {installation}')==b'0'
        assert catalog_bytes()==saved
        run(vm,'alpha')
    finally: close(vm)
    vm=boot()
    try:
        assert command(vm,'.applications.alpha.code').startswith(b'ImageRef code #')
        assert command(vm,'field pinned')==b'true'
        run(vm,'beta')
    finally: close(vm)
    generations=bank_generations()
    assert len(generations)==2
    newest=max(generations)[1]
    raw=bytearray(disk.read_bytes())
    raw[(4+30*newest)*4096+20]^=1
    disk.write_bytes(raw)
    vm=boot()
    try:
        run(vm,'alpha')
        assert command(vm,'run beta')==b'launch failed'
        assert int(command(vm,f'install beta 0 {installation}'))>0
        run(vm,'beta')
    finally: close(vm)
    assert len(bank_generations())==2
    raw=bytearray(disk.read_bytes())
    for bank in range(2): raw[(4+30*bank)*4096+20]^=1
    disk.write_bytes(raw)
    saved=catalog_bytes()
    vm=boot()
    try:
        assert vm.stdout.readline().strip()==b'application catalog recovery'
        assert command(vm,f'install gamma 0 {installation}')==b'0'
        assert catalog_bytes()==saved
        vm.stdin.write(control('0')); vm.stdin.flush()
        assert vm.stdout.readline().strip()==b'42'
        assert vm.stdout.readline().strip()==b'app exited'
    finally: close(vm)
    print('catalog survives reboot, falls back to previous bank and fails closed when both invalid')
